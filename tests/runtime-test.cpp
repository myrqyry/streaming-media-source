#include "media-runtime.hpp"
#include "metadata-command.hpp"
#include "resolver.hpp"
#include "runtime-update.hpp"
#include <QCryptographicHash>
#include <QCoreApplication>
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
static QString executablePath(const QString &path) {
#ifdef Q_OS_WIN
  return path + ".exe";
#else
  return path;
#endif
}
static void fixture(const QString &path, bool executable = true) {
  QFile f(executablePath(path));
  check(f.open(QIODevice::WriteOnly), "fixture");
  f.write("fixture");
  f.close();
#ifndef Q_OS_WIN
  check(f.setPermissions(
            QFileDevice::ReadOwner | QFileDevice::WriteOwner |
            (executable ? QFileDevice::ExeOwner : QFileDevice::Permissions{})),
        "permissions");
#else
  // Windows determines executability by extension, not Unix mode bits.
  if (!executable)
    check(f.remove(), "missing executable fixture");
#endif
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  // Only fixed messages cross the extractor boundary. Never echo stderr.
  auto temporary = classifyExtractorFailure("ERROR: HTTP Error 503: Service Unavailable https://example.invalid/?token=SECRET");
  check(temporary.retryable && temporary.message.contains("503") &&
        !temporary.message.contains("SECRET") && !temporary.message.contains("http"), "safe transient diagnostic");
  auto proxyAuth = classifyExtractorFailure("ERROR: Tunnel connection failed: 407 Proxy Authentication Required PRIVATE_FIXTURE");
  check(!proxyAuth.retryable && proxyAuth.message == "Media extractor proxy requires authentication (407)", "distinct safe proxy authentication diagnostic");
  auto limited = classifyExtractorFailure("ERROR: HTTP Error 429: Too Many Requests");
  check(!limited.retryable && limited.message.contains("429"), "do not hammer rate limits");
  check(!classifyExtractorFailure("ERROR: This video is private").retryable, "private video is terminal");
  check(!classifyExtractorFailure("ERROR: Sign in to confirm you’re not a bot").retryable, "sign-in restriction is terminal");
  check(!classifyExtractorFailure("ERROR: Video unavailable").retryable, "unavailable video is terminal");
  check(classifyExtractorFailure("ERROR: The read operation timed out").retryable, "timeout can retry");
  check(classifyExtractorFailure("ERROR: unexpected provider response SECRET").retryable &&
        !classifyExtractorFailure("ERROR: unexpected provider response SECRET").message.contains("SECRET"), "unknown failure bounded and private");
  for (auto text : {"ERROR: This video is private", "ERROR: This video has been removed by the uploader", "ERROR: [youtube] abcdefghijk: Private video. Sign in if you have been granted access"})
    check(classifyExtractorFailure(text).kind == MediaFailureKind::UnavailableItem, "explicit item unavailable");
  for (auto text : {"ERROR: Video unavailable", "ERROR: HTTP Error 404", "ERROR: Sign in to confirm you are not a bot",
                    "ERROR: HTTP Error 503: Service Unavailable", "ERROR: HTTP Error 429", "ERROR: HTTP Error 403",
                    "ERROR: JavaScript runtime missing; video unavailable", "ERROR: This video is private; HTTP Error 503",
                    "ERROR: unsupported URL", "ERROR: no space left on device", "ERROR: SSL certificate verification failed",
                    "ERROR: unexpected provider response", "ERROR: Could not extract private video metadata", "WARNING: Private video\nERROR: unexpected provider response"})
    check(classifyExtractorFailure(text).kind != MediaFailureKind::UnavailableItem, "ambiguous or infrastructure failure must not skip");
  QTemporaryDir tmp;
  auto root = tmp.path();
  QDir(root).mkdir("bundled");
  QDir(root).mkdir("system");
  fixture(root + "/system/yt-dlp");
  fixture(root + "/system/node");
  fixture(root + "/bundled/yt-dlp");
  fixture(root + "/bundled/deno");
  auto r = findMediaRuntime(root + "/bundled", {root + "/system"}, false);
  check(r.bundled && r.extractor == executablePath(root + "/bundled/yt-dlp") &&
            r.js == executablePath(root + "/bundled/deno") &&
            r.engine == "deno",
        "complete bundle preferred");
  QFile::remove(executablePath(root + "/bundled/deno"));
  r = findMediaRuntime(root + "/bundled", {root + "/system"}, false);
  check(!r.bundled && r.extractor == executablePath(root + "/system/yt-dlp") &&
            r.engine == "node",
        "incomplete bundle uses complete system pair");
  fixture(root + "/bundled/deno", false);
  r = findMediaRuntime(root + "/bundled", {}, false);
  check(!r.ready(), "nonexecutable bundle rejected, no implicit PATH fallback");
  // A module-only install must find a complete user-provided pair
  // without PATH configuration or accidental mixing of partial pairs.
  auto managed = root + "/managed";
  auto manual = manualRuntimeDirectory(managed);
  check(QDir().mkpath(manual), "manual directory");
  fixture(manual + "/yt-dlp");
  r = selectMediaRuntime(root + "/missing", managed, {}, false);
  check(!r.ready(), "incomplete user pair rejected");
  fixture(manual + "/deno");
  r = selectMediaRuntime(root + "/missing", managed, {}, false);
  check(r.ready() && r.userProvided && !r.bundled &&
            r.extractor == executablePath(manual + "/yt-dlp") &&
            r.js == executablePath(manual + "/deno"),
        "user runtime selected without PATH");
  r = selectMediaRuntime(root + "/bundled", managed, {root + "/system"}, false);
  check(r.userProvided, "user runtime preferred over system fallback");
  if(runtimeUpdatesSupported()){
    const auto managedManual=runtimeUpdateRoot(root+"/missing",managed);
    check(managedManual==managed+"/manual-updates","manual update storage separate");
    check(runtimeUpdateBase(root+"/missing",managed)==manual,"manual pair update base");
    QByteArray bytes="verified fixture";
    RuntimeRelease update{"2026.12.1",QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex(),bytes.size(),{}};
    check(installVerifiedRuntime(managedManual,update,bytes),"managed manual activation");
    r=selectMediaRuntime(root+"/missing",managed,{},false);
    check(r.ready()&&r.userProvided&&r.updated&&r.extractor==activeRuntimeExecutable(managedManual)&&r.js==executablePath(manual+"/deno"),"manual update selected with original Deno");
    check(clearRuntimeOverride(managedManual),"manual rollback");
    r=selectMediaRuntime(root+"/missing",managed,{},false);
    check(r.extractor==executablePath(manual+"/yt-dlp")&&!r.updated,"manual rollback restores original");
  }
  fixture(root + "/bundled/deno");
  r = selectMediaRuntime(root + "/bundled", managed, {root + "/system"}, false);
  check(r.bundled && !r.userProvided, "complete pinned bundle stays preferred");
  const auto relative = QDir::current().relativeFilePath(root);
  r = selectMediaRuntime(relative + "/bundled/.", relative + "/managed/.", {}, false);
  check(r.ready() && r.bundled && !r.updated &&
            r.extractor == executablePath(root + "/bundled/yt-dlp"),
        "relative bundle without override is not marked updated");
  r = selectMediaRuntime(relative + "/missing", relative + "/managed/.", {}, false);
  check(r.ready() && r.userProvided && !r.updated &&
            r.extractor == executablePath(manual + "/yt-dlp"),
        "relative manual runtime without override is not marked updated");

  check(manualRuntimeDirectory({}).isEmpty(),
        "empty managed path never relative");
  // The dock's offscreen metadata extractor must match foreground runtime
  // selection and cannot silently use an ambient JS engine on PATH.
  const auto clip = QStringLiteral("https://clips.twitch.tv/HyperWimpyCourgetteLitty-FgZ8Z7UWKlWBjo2e");
  const MediaRuntime selected{executablePath(manual+"/yt-dlp"),
                              executablePath(manual+"/deno"), "deno"};
  const auto metadataArgs = metadataExtractorArguments(selected, clip);
  const auto jsFlag = metadataArgs.indexOf("--js-runtimes");
  const auto providerFlag = metadataArgs.indexOf("--use-extractors");
  check(metadataArgs.contains("--no-js-runtimes") &&
            jsFlag >= 0 && jsFlag + 1 < metadataArgs.size() &&
            metadataArgs[jsFlag+1] == "deno:" + selected.js &&
            providerFlag >= 0 && providerFlag + 1 < metadataArgs.size() &&
            metadataArgs[providerFlag+1] == "twitch:clips" &&
            metadataArgs.last() == clip,
        "queued-item metadata uses selected JS engine and provider scope");
  const auto nodeArgs = metadataExtractorArguments(
      {selected.extractor, executablePath(root+"/system/node"), "node"}, clip);
  check(nodeArgs.contains("node:" + executablePath(root+"/system/node")) &&
            !nodeArgs.contains("deno:" + selected.js),
        "metadata uses selected system Node rather than guessed Deno");
  check(validMediaUrl("https://r1.googlevideo.com/video?x=%2F"),
        "valid rendition");
  check(!validMediaUrl("https://googlevideo.com.evil.invalid/x"),
        "reject hostile redirect");
  check(!validMediaUrl("http://r1.googlevideo.com/x"), "reject downgrade");
  check(!validMediaUrl("https://r1.googlevideo.com:81/x"),
        "reject nonstandard port");
}
