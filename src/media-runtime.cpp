#include "media-runtime.hpp"
#include "resolver.hpp"
#include "runtime-update.hpp"
#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QStandardPaths>
#include <QRegularExpression>
#include <QTimer>
#include <algorithm>

static QString executable(const QString &path) {
  QFileInfo f(path);
  return f.isFile() && f.isExecutable() ? f.absoluteFilePath() : QString{};
}
static QString executableName(const QString &name) {
#ifdef Q_OS_WIN
  return name + ".exe";
#else
  return name;
#endif
}
MediaRuntime findMediaRuntime(const QString &bundle, const QStringList &paths,
                              bool systemFallback) {
  if (!bundle.isEmpty()) {
    auto yt = executable(QDir(bundle).filePath(executableName("yt-dlp")));
    auto deno = executable(QDir(bundle).filePath(executableName("deno")));
    if (!yt.isEmpty() && !deno.isEmpty())
      return {yt, deno, "deno", true};
  }
  auto find = [&](const QString &name) {
    for (const auto &dir : paths) {
      auto p = executable(QDir(dir).filePath(executableName(name)));
      if (!p.isEmpty())
        return p;
    }
    if (!systemFallback)
      return QString{};
    auto p = QStandardPaths::findExecutable(executableName(name));
    if (!p.isEmpty())
      return p;
    p = executable(QDir::homePath() + "/.local/bin/" + executableName(name));
    if (!p.isEmpty())
      return p;
    if (name == "node") {
      QDir nvm(QDir::homePath() + "/.nvm/versions/node");
      for (auto v : nvm.entryList(QDir::Dirs | QDir::NoDotAndDotDot,
                                  QDir::Name | QDir::Reversed)) {
        p = executable(nvm.filePath(v + "/bin/node"));
        if (!p.isEmpty())
          return p;
      }
    }
    return QString{};
  };
  auto yt = find("yt-dlp"), js = find("deno");
  if (!yt.isEmpty() && !js.isEmpty())
    return {yt, js, "deno", false};
  js = find("node");
  if (!yt.isEmpty() && !js.isEmpty())
    return {yt, js, "node", false};
  return {};
}
QByteArray probeMediaHttps(const QString &url, bool hls,
                           std::chrono::steady_clock::time_point deadline,
                           const std::function<bool()> &cancelled,
                           MediaProvider provider, QString *effectiveUrl,
                           const QString &proxy) {
  using namespace std::chrono;
  auto end = std::min(deadline, steady_clock::now() + seconds(5));
  QNetworkAccessManager network;
  if (!proxy.isEmpty()) {
    const QUrl address(proxy);
    network.setProxy(QNetworkProxy(QNetworkProxy::HttpProxy, address.host(),
                                   quint16(address.port())));
  }
  QUrl next(url, QUrl::StrictMode);
  for (int redirects = 0; redirects <= 3; ++redirects) {
    if (cancelled() || steady_clock::now() >= end ||
        !validMediaUrl(QString::fromLatin1(next.toEncoded()), provider))
      return {};
    QNetworkRequest request(next);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute,
                         QNetworkRequest::ManualRedirectPolicy);
    request.setRawHeader("Accept-Encoding", "identity");
    if (!hls)
      request.setRawHeader("Range", "bytes=0-1023");
    auto *reply = network.get(request);
    constexpr qint64 limit = 1048576;
    reply->setReadBufferSize(limit + 1);
    QEventLoop loop;
    QTimer timer;
    timer.setInterval(50);
    QByteArray body;
    bool rejected = false;
    auto consume = [&] {
      if (rejected)
        return;
      body += reply->readAll();
      if (body.size() > limit) {
        rejected = true;
        reply->abort();
      }
    };
    QObject::connect(reply, &QNetworkReply::readyRead, &loop, consume);
    QObject::connect(reply, &QNetworkReply::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timer, &QTimer::timeout, &loop, [&] {
      if (cancelled() || steady_clock::now() >= end) {
        rejected = true;
        reply->abort();
      }
    });
    timer.start();
    if (!reply->isFinished())
      loop.exec();
    timer.stop();
    consume();
    auto status =
        reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
    auto redir =
        reply->attribute(QNetworkRequest::RedirectionTargetAttribute).toUrl();
    bool ok = !rejected && reply->error() == QNetworkReply::NoError;
    delete reply;
    if (!ok)
      return {};
    if (status >= 300 && status < 400 && !redir.isEmpty()) {
      next = next.resolved(redir);
      continue;
    }
    if (status >= 200 && status < 300) {
      if (effectiveUrl)
        *effectiveUrl = QString::fromLatin1(next.toEncoded());
      return body;
    }
    return {};
  }
  return {};
}

QString manualRuntimeDirectory(const QString &managed) {
  return managed.isEmpty() ? QString{} : QDir(managed).filePath("manual");
}

ManualRuntimeStatus manualRuntimeStatus(const QString &managed) {
  const auto path = manualRuntimeDirectory(managed);
  if (path.isEmpty())
    return {};
  const QDir dir(path);
  return {!executable(dir.filePath(executableName("yt-dlp"))).isEmpty(),
          !executable(dir.filePath(executableName("deno"))).isEmpty()};
}

MediaRuntime selectMediaRuntime(const QString &bundle, const QString &managed,
                                const QStringList &paths, bool systemFallback) {
  auto engine = findMediaRuntime(bundle, {}, false);
  if (engine.ready()) {
    auto updated = runtimeUpdatesSupported()
        ? preferredRuntimeExecutable(bundle, managed) : QString{};
    if (!updated.isEmpty() && updated != engine.extractor) {
      engine.extractor = updated;
      engine.updated = true;
    }
    return engine;
  }
  engine = findMediaRuntime(manualRuntimeDirectory(managed), {}, false);
  if (engine.ready()) {
    engine.bundled = false;
    engine.userProvided = true;
    if (runtimeUpdatesSupported()) {
      auto updated = preferredRuntimeExecutable(manualRuntimeDirectory(managed),
                                              runtimeUpdateRoot(bundle, managed));
      if (!updated.isEmpty() && updated != engine.extractor) {
        engine.extractor = updated;
        engine.updated = true;
      }
    }
    return engine;
  }
  return findMediaRuntime({}, paths, systemFallback);
}

ExtractorFailure classifyExtractorFailure(const QByteArray &stderrText) {
  const auto error = stderrText.toLower();
  auto has = [&](const char *pattern) { return error.contains(pattern); };
  if (has("proxy authentication required") || has("http error 407") ||
      has("407 proxy"))
    return {"Media extractor proxy requires authentication (407)", false};
  if (has("http error 429") || has("too many requests"))
    return {"Media provider rate limited requests (429); retry later", false};
  if (has("no space left on device") || has("disk quota exceeded"))
    return {"Media extractor ran out of disk space", false};
  if (has("http error 403"))
    return {"Media provider refused the request (403); check access or retry later", false};
  if (has("http error 503"))
    return {"Media provider temporarily unavailable (503)", true};
  if (has("http error 500") || has("http error 502") || has("http error 504"))
    return {"Media provider server error (5xx)", true};
  if (has("timed out") || has("timeout") || has("connection reset") ||
      has("temporary failure in name resolution") || has("network is unreachable"))
    return {"Media provider network connection failed or timed out", true};
  if (has("certificate verify failed") || has("ssl certificate"))
    return {"Media extractor could not verify the TLS certificate", false};
  if (has("challenge solving failed") || has("javascript runtime") ||
      has("signature solving failed"))
    return {"Media extractor JavaScript challenge failed; check engine updates", false};
  // Only explicit item-specific diagnostics are skip eligible. Generic
  // unavailability, access restrictions and HTTP failures are ambiguous.
  if (has("not a bot") || has("login required") || has("authentication required") ||
      has("age-restricted") || has("members-only"))
    return {"Media provider requires sign-in or restricted access", false};
  static const QRegularExpression itemError(
      R"(^error:[ \t]*(?:\[[^\]\r\n]+\][ \t]+[^:\r\n]+:[ \t]*)?(?:private video|(?:this )?video is private|(?:this )?video has been removed by the uploader)(?:[.! \t\r]|$))",
      QRegularExpression::MultilineOption);
  if (!has("http error") && itemError.match(QString::fromUtf8(error)).hasMatch())
    return {"Media is private or removed", false, MediaFailureKind::UnavailableItem};
  if (has("sign in"))
    return {"Media provider requires sign-in or restricted access", false};
  if (has("private video") || has("video is private") ||
      has("video unavailable") || has("video is unavailable") ||
      has("not available in your country") || has("unsupported url") || has("http error 404"))
    return {"Media is unavailable, private, or unsupported", false};
  return {"Media extractor failed; check provider availability or engine updates", true};
}
