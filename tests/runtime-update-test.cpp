#include "runtime-update.hpp"
#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdlib>
#include <iostream>
static void check(bool ok, const char *msg) {
  if (!ok) {
    std::cerr << msg << '\n';
    std::exit(1);
  }
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  const QByteArray digest(64, 'a');
  auto json =
      QByteArray(
          R"({"tag_name":"2026.11.24","draft":false,"prerelease":false,"assets":[{"name":"yt-dlp_linux","size":1024,"digest":"sha256:)") +
      digest +
      R"(","browser_download_url":"https://github.com/yt-dlp/yt-dlp/releases/download/2026.11.24/yt-dlp_linux"}]})";
  auto release = parseRuntimeRelease(json, RuntimePlatform::LinuxX64);
  check(release && release->version == "2026.11.24" && release->size == 1024,
        "exact official stable asset");
  check(parseRuntimeRelease(json, RuntimePlatform::LinuxX64).has_value(),"Linux asset");
  for(auto pair : {std::pair{RuntimePlatform::WindowsX64,"yt-dlp.exe"},
                  std::pair{RuntimePlatform::MacOS,"yt-dlp_macos"}}){
    auto native=json;native.replace("yt-dlp_linux",pair.second);
    check(parseRuntimeRelease(native,pair.first).has_value(),"platform exact asset");
    check(!parseRuntimeRelease(json,pair.first),"wrong architecture asset rejected");
    check(!parseRuntimeRelease(native,RuntimePlatform::LinuxX64),"cross-platform asset rejected");
  }
  check(!parseRuntimeRelease(json,RuntimePlatform::Unsupported),"unsupported platform");
  auto bad = json;
  bad.replace("github.com/yt-dlp", "evil.invalid/yt-dlp");
  check(!parseRuntimeRelease(bad, RuntimePlatform::LinuxX64), "reject foreign asset");
  bad = json;
  bad.replace("sha256:", "sha1:");
  check(!parseRuntimeRelease(bad, RuntimePlatform::LinuxX64), "require SHA256");
  bad = json;
  bad.replace("prerelease\":false", "prerelease\":true");
  check(!parseRuntimeRelease(bad, RuntimePlatform::LinuxX64), "stable only");
  check(newerRuntime("2026.11.24", "2026.11.9"), "numeric version comparison");
  check(!newerRuntime("2026.11.9", "2026.11.24"), "never downgrade");
  check(!newerRuntime("../escape", "2026.11.24"), "invalid version rejected");
  check(!runtimeDownloadUrl(QUrl("https://github.com.evil.invalid/x")),
        "redirect host boundary");
  check(!runtimeDownloadUrl(QUrl("http://github.com/x")), "TLS only");
  // Run native filesystem activation on every supported host.
  if(runtimeUpdatesSupported()) {
  QTemporaryDir tmp;
  auto root = tmp.path();
  QByteArray bytes = "sample executable";
  auto sha =
      QCryptographicHash::hash(bytes, QCryptographicHash::Sha256).toHex();
  RuntimeRelease fixture{"2026.11.24", sha, bytes.size(), QUrl()};
  check(!installVerifiedRuntime(root, fixture, "corrupt"),
        "reject corrupt bytes");
  check(activeRuntimeVersion(root).isEmpty(),
        "failure leaves active marker untouched");
  check(installVerifiedRuntime(root, fixture, bytes),
        "verified bytes installed");
  check(activeRuntimeVersion(root) == fixture.version,
        "activate only verified version");
  auto path = activeRuntimeExecutable(root);
  check(QFile::exists(path), "active executable exists");
  auto bundle = root + "/bundle";
  QDir().mkpath(bundle);
  QFile marker(bundle + "/yt-dlp-version.txt");
  check(marker.open(QIODevice::WriteOnly), "bundle marker");
  marker.write("2026.11.25\n");
  marker.close();
  const auto original=bundle +
#ifdef Q_OS_WIN
      "/yt-dlp.exe";
#else
      "/yt-dlp";
#endif
  check(preferredRuntimeExecutable(bundle, root) == original,
        "newer bundle beats stale override");
  check(marker.open(QIODevice::WriteOnly | QIODevice::Truncate),
        "older bundle marker");
  marker.write("2026.11.23\n");
  marker.close();
  check(preferredRuntimeExecutable(bundle, root) == path,
        "newer verified override selected");
  check(clearRuntimeOverride(root), "rollback");
  check(activeRuntimeVersion(root).isEmpty() && QFile::exists(path),
        "rollback preserves running executable");
  }
}
