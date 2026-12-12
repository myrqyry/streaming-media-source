#pragma once
#include <QByteArray>
#include <QProcess>
#include <QProcessEnvironment>
#include <QStringList>
#include <algorithm>
#include <chrono>
#include <functional>
#ifdef Q_OS_UNIX
#include <signal.h>
#include <unistd.h>
#endif

enum class ProcessState { Exited, Crashed, StartFailed, Cancelled, TimedOut, OutputLimit };
struct ProcessResult {
  ProcessState state = ProcessState::StartFailed;
  int exitCode = -1;
  QByteArray output, diagnostics;
};

// Configure before start(). Only the process created by this invocation
// and children that remain in its group are owned by the caller.
inline void configureOwnedProcess(QProcess &process) {
#ifdef Q_OS_UNIX
  process.setChildProcessModifier([] {
    if (::setpgid(0, 0) != 0)
      ::_exit(127);
  });
#else
  (void)process;
#endif
}
inline void killOwnedProcess(QProcess &process) {
  if (process.state() == QProcess::NotRunning)
    return;
#ifdef Q_OS_UNIX
  // Never retain a PID after Qt has reaped the group leader, or signal
  // the group unless the live child is verified as its leader.
  const auto pid = static_cast<pid_t>(process.processId());
  if (pid > 0 && ::getpgid(pid) == pid) {
    if (::kill(-pid, SIGKILL) == 0)
      return;
  }
#endif
  process.kill();
}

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
  configureOwnedProcess(process);
  process.setProcessEnvironment(environment);
  auto stop = [&] {
    if (process.state() == QProcess::NotRunning)
      return;
#ifdef Q_OS_UNIX
    killOwnedProcess(process);
    process.waitForFinished(1000);
#else
    process.terminate();
    if (!process.waitForFinished(150)) {
      process.kill();
      process.waitForFinished(1000);
    }
#endif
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
