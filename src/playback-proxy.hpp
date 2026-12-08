#pragma once
#include <QProcessEnvironment>
#include <QUrl>
#include <optional>

inline constexpr auto extractorProxyVariable =
    "STREAMING_MEDIA_EXTRACTOR_PROXY";
inline constexpr auto playbackProxyVariable = "STREAMING_MEDIA_HTTP_PROXY";
inline constexpr auto playbackProxyError =
    "Invalid playback proxy or conflicting bypass/extractor proxy settings";

inline bool loopbackHlsEnabled(const QProcessEnvironment &env) {
  return env.value("no_proxy") == "127.0.0.1" &&
         (env.value("NO_PROXY").isEmpty() ||
          env.value("NO_PROXY") == "127.0.0.1");
}

inline std::optional<QString> playbackProxy(const QProcessEnvironment &env) {
  const auto value = env.value(playbackProxyVariable);
  if (value.isEmpty())
    return QString{};
  const QUrl url(value, QUrl::StrictMode);
  // FFmpeg can log its own options, and does not implement SOCKS here.
  if (!url.isValid() || url.scheme() != "http" || url.host().isEmpty() ||
      url.port() <= 0 || url.authority().contains('@') ||
      (!url.path().isEmpty() && url.path() != "/") || url.hasQuery() ||
      url.hasFragment() ||
      ((!env.value("no_proxy").isEmpty() || !env.value("NO_PROXY").isEmpty()) &&
       !loopbackHlsEnabled(env)))
    return std::nullopt;
  auto normalized = url;
  normalized.setPath({});
  const auto address = QString::fromLatin1(normalized.toEncoded());
  const auto extractor = env.value(extractorProxyVariable);
  if (!extractor.isEmpty() && extractor != address)
    return std::nullopt;
  return address;
}

// Stock FFmpeg does not propagate proxy options to local HLS segments.
// Only the validated loopback HLS path admits HTTP playlist metadata.
inline QString playbackOptions(const QString &options, const QString &proxy,
                               bool loopbackHls = false) {
  if (proxy.isEmpty())
    return options;
  if (loopbackHls)
    return "protocol_whitelist=http,https,tcp,tls,httpproxy "
           "allowed_extensions=ALL http_proxy=" +
           proxy;
  return "protocol_whitelist=https,tcp,tls,httpproxy http_proxy=" + proxy;
}
