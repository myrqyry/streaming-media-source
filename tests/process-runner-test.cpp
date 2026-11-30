#include "process-runner.hpp"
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
