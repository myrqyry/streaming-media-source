#pragma once
#include <QByteArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>
#include <algorithm>
#include <chrono>
#include <functional>

enum class ProcessState { Exited, Crashed, StartFailed, Cancelled, TimedOut, OutputLimit };
struct ProcessResult {
  ProcessState state = ProcessState::StartFailed;
  int exitCode = -1;
  QByteArray output, diagnostics;
};

// Worker-thread utility: no shell, no event-loop dependency, no output logging.
// Cap retained bytes even when the child exits before the first polling cycle.
inline ProcessResult runBoundedProcess(
    const QString &program, const QStringList &args,
    std::chrono::steady_clock::time_point deadline, qsizetype outputLimit,
    qsizetype diagnosticsLimit, const std::function<bool()> &cancelled,
    const QProcessEnvironment &environment = QProcessEnvironment::systemEnvironment()) {
  using namespace std::chrono;
  ProcessResult result;
  auto interruption = [&] {
    if (cancelled())
      return ProcessState::Cancelled;
    if (steady_clock::now() >= deadline)
      return ProcessState::TimedOut;
    return ProcessState::Exited;
  };
  auto remaining = [&] {
    return int(std::clamp<qint64>(
        duration_cast<milliseconds>(deadline - steady_clock::now()).count(), 1, 50));
  };
  if ((result.state = interruption()) != ProcessState::Exited)
    return result;
  if (outputLimit < 0 || diagnosticsLimit < 0) {
    result.state = ProcessState::StartFailed;
    return result;
  }
  QProcess process;
  process.setProcessEnvironment(environment);
  auto stop = [&] {
    if (process.state() == QProcess::NotRunning)
      return;
    process.terminate();
    if (!process.waitForFinished(150)) {
      process.kill();
      process.waitForFinished(1000);
    }
  };
  auto drain = [&] {
    auto bytes = process.readAllStandardOutput();
    const auto room = outputLimit - result.output.size();
    const bool fits = bytes.size() <= room;
    result.output += bytes.left(room);
    auto err = process.readAllStandardError();
    if (err.size() >= diagnosticsLimit)
      result.diagnostics = err.right(diagnosticsLimit);
    else {
      result.diagnostics = result.diagnostics.right(diagnosticsLimit - err.size());
      result.diagnostics += err;
    }
    return fits;
  };
  process.start(program, args);
  auto startupDeadline = std::min(deadline, steady_clock::now() + milliseconds(1500));
  while (process.state() == QProcess::Starting) {
    process.waitForStarted(remaining());
    result.state = interruption();
    if (result.state != ProcessState::Exited) {
      stop();
      return result;
    }
    if (steady_clock::now() >= startupDeadline && process.state() == QProcess::Starting) {
      stop();
      result.state = ProcessState::StartFailed;
      return result;
    }
  }
  if (process.error() == QProcess::FailedToStart) {
    result.state = ProcessState::StartFailed;
    return result;
  }
  process.closeWriteChannel();
  for (;;) {
    if (!drain()) {
      result.state = ProcessState::OutputLimit;
      stop();
      return result;
    }
    if ((result.state = interruption()) != ProcessState::Exited) {
      stop();
      return result;
    }
    if (process.state() == QProcess::NotRunning)
      break;
    process.waitForFinished(remaining());
  }
  result.exitCode = process.exitCode();
  result.state = process.exitStatus() == QProcess::NormalExit
                     ? ProcessState::Exited : ProcessState::Crashed;
  return result;
}
