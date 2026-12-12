#pragma once
#include "resolver.hpp"
#include <QByteArray>
#include <QString>
#include <QStringList>
#include <chrono>
#include <functional>
struct MediaRuntime {
  QString extractor, js, engine;
  bool bundled = false;
  bool updated = false;
  bool userProvided = false;
  bool ready() const { return !extractor.isEmpty() && !js.isEmpty(); }
};
MediaRuntime findMediaRuntime(const QString &bundle,
                              const QStringList &paths = {},
                              bool systemFallback = true);
QByteArray probeMediaHttps(const QString &url, bool hls,
                           std::chrono::steady_clock::time_point deadline,
                           const std::function<bool()> &cancelled,
                           MediaProvider provider = MediaProvider::YouTube,
                           QString *effectiveUrl = nullptr,
                           const QString &proxy = {});

QString manualRuntimeDirectory(const QString &managed);
struct ManualRuntimeStatus {
  bool extractor = false, deno = false;
};
ManualRuntimeStatus manualRuntimeStatus(const QString &managed);
MediaRuntime selectMediaRuntime(const QString &bundle, const QString &managed,
                                const QStringList &paths = {},
                                bool systemFallback = true);

// Classify untrusted stderr into fixed, safe diagnostics. Never return raw
// extractor text (it may contain signed URLs, credentials, or local paths).
struct ExtractorFailure {
  QString message;
  bool retryable;
  MediaFailureKind kind = MediaFailureKind::Other;
};
ExtractorFailure classifyExtractorFailure(const QByteArray &stderrText);
