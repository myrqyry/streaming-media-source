#include "process-runner.hpp"
#include "extractor-proxy.hpp"
#include "playback-proxy.hpp"
#include <QCoreApplication>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>
using namespace std::chrono;
static void check(bool ok, const char *message) {
  if (!ok) { std::fprintf(stderr, "%s\n", message); std::exit(1); }
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  if (argc == 2) {
    QByteArray mode(argv[1]);
    if (mode == "flood") {
      QByteArray bytes(8192, 'x');
      std::fwrite(bytes.constData(), 1, bytes.size(), stdout);
    } else if (mode == "diagnostics") {
      QByteArray bytes(8192, 'e');
      std::fwrite(bytes.constData(), 1, bytes.size(), stderr);
      std::fputs("END", stderr);
      std::fputs("ok", stdout);
      return 7;
    } else if (mode == "proxy") {
      const auto value = qgetenv("https_proxy");
      std::fwrite(value.constData(), 1, value.size(), stdout);
      if (qEnvironmentVariableIsSet("no_proxy"))
        return 9;
      // The subprocess fixture must retain real runtime search paths.
      if (qgetenv("PATH") == "fixture" || qgetenv("STREAMING_TEST_RUNTIME_MARKER") != "retained")
        return 10;
    } else if (mode == "sleep") {
      std::this_thread::sleep_for(seconds(10));
    } else {
      std::fputs("ok", stdout);
    }
    return 0;
  }
  const auto self = app.applicationFilePath();
  auto run = [&](const QString &mode, int ms = 3000,
                 const std::function<bool()> &cancel = [] { return false; }) {
    return runBoundedProcess(self, {mode}, steady_clock::now() + milliseconds(ms),
                             1024, 128, cancel);
  };
  QProcessEnvironment original;
  original.insert("PATH", "fixture");
  original.insert("https_proxy", "http://original.invalid:8080");
  original.insert("no_proxy", "*");
  const auto unchanged = extractorEnvironment(original, {});
  check(unchanged && *unchanged == original, "unset preserves inherited environment");
  const auto scoped = extractorEnvironment(original, "socks5://127.0.0.1:1080");
  check(scoped && scoped->value("https_proxy") == "socks5://127.0.0.1:1080" &&
        scoped->value("http_proxy") == scoped->value("https_proxy") &&
        !scoped->contains("no_proxy") && scoped->value("PATH") == "fixture" &&
        original.contains("no_proxy"), "isolated proxy override");
  for (const auto &bad : {"ftp://localhost:21", "http://:8080",
                          "http://localhost:0", "http://localhost:8080/path",
                          "http://localhost:8080?secret", "http://localhost",
                          "https://localhost:443"})
    check(!extractorEnvironment(original, bad), "reject invalid or unsupported proxy");
  // Keep the synthetic environment above for exact transformation tests,
  // but launch a real dynamically linked executable with the runtime's
  // inherited environment (not a fictitious PATH). Windows needs Qt DLLs.
  auto runtime = QProcessEnvironment::systemEnvironment();
  runtime.insert("STREAMING_TEST_RUNTIME_MARKER", "retained");
  runtime.insert("no_proxy", "*");
  const auto childEnv = extractorEnvironment(runtime, "socks5://127.0.0.1:1080");
  check(childEnv && childEnv->value("PATH") == runtime.value("PATH") &&
        runtime.contains("no_proxy"), "preserve runtime environment");
  const auto child = runBoundedProcess(self, {"proxy"}, steady_clock::now()+seconds(2),
                                        1024, 128, [] { return false; }, *childEnv);
  if (child.state != ProcessState::Exited || child.exitCode != 0)
    std::fprintf(stderr, "Child state=%d exit=%d\n", int(child.state), child.exitCode);
  check(child.state == ProcessState::Exited && child.exitCode == 0 &&
        child.output == "socks5://127.0.0.1:1080", "actual scoped child environment");
  QProcessEnvironment routeEnv;
  const auto off = playbackProxy(routeEnv);
  check(off && off->isEmpty(), "default playback route unchanged");
  routeEnv.insert(playbackProxyVariable, "http://127.0.0.1:8080");
  auto route = playbackProxy(routeEnv);
  check(route && *route == "http://127.0.0.1:8080", "explicit HTTP playback proxy");
  check(playbackOptions({}, *route) ==
        "protocol_whitelist=https,tcp,tls,httpproxy http_proxy=http://127.0.0.1:8080",
        "restrict direct network path when proxy enabled");
  check(playbackOptions("protocol_whitelist=file", {}) == "protocol_whitelist=file",
        "default/local options unchanged");
  check(!loopbackHlsEnabled(routeEnv), "direct mode without loopback bypass");
  routeEnv.insert("no_proxy", "127.0.0.1");
  check(playbackProxy(routeEnv) && loopbackHlsEnabled(routeEnv),
        "exact IPv4 loopback bypass enables private playlists");
  routeEnv.insert("NO_PROXY", "127.0.0.1,googlevideo.com");
  check(!playbackProxy(routeEnv), "reject remote bypass");
  routeEnv.remove("NO_PROXY");
  check(playbackOptions({}, *route, true) ==
        "protocol_whitelist=http,https,tcp,tls,httpproxy allowed_extensions=ALL http_proxy=http://127.0.0.1:8080",
        "HLS permits HTTP metadata but no file protocol");
  routeEnv.insert("no_proxy", "*");
  check(!playbackProxy(routeEnv), "reject FFmpeg bypass");
  routeEnv.remove("no_proxy");
  routeEnv.insert(extractorProxyVariable, "socks5://127.0.0.1:1080");
  check(!playbackProxy(routeEnv), "reject conflicting extractor route");
  routeEnv.remove(extractorProxyVariable);
  for (const auto &bad : {"socks5://localhost:1080", "http://secret:pw@localhost:8080",
                          "http://localhost:8080/path", "http://localhost:8080?x=1",
                          "http://localhost:0", "http://localhost:8080#x"}) {
    routeEnv.insert(playbackProxyVariable, bad);
    check(!playbackProxy(routeEnv), "reject unsupported or credential-bearing playback proxy");
  }
  auto ok = run("ok");
  check(ok.state == ProcessState::Exited && ok.exitCode == 0 && ok.output == "ok",
        "successful child");
  auto big = run("flood");
  check(big.state == ProcessState::OutputLimit && big.output.size() <= 1024,
        "fast exit cannot bypass output cap");
  auto err = run("diagnostics");
  check(err.state == ProcessState::Exited && err.exitCode == 7 &&
        err.diagnostics.size() == 128 && err.diagnostics.endsWith("END"),
        "bounded stderr tail and exit status");
  auto start = steady_clock::now();
  check(run("sleep", 100).state == ProcessState::TimedOut, "deadline");
  check(steady_clock::now() - start < seconds(3), "prompt termination");
  check(run("sleep", 3000, [] { return true; }).state == ProcessState::Cancelled,
        "pre-cancelled launch");
  start = steady_clock::now();
  check(run("sleep", 3000, [&] { return steady_clock::now()-start > milliseconds(100); }).state ==
        ProcessState::Cancelled, "cancel running child");
  check(runBoundedProcess(self + ".missing", {}, steady_clock::now()+seconds(2),
                           1024, 128, [] { return false; }).state ==
        ProcessState::StartFailed, "missing executable");
}
