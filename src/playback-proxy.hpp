#pragma once
#include <QProcessEnvironment>
#include <QUrl>
#include <optional>

inline constexpr auto extractorProxyVariable =
    "STREAMING_MEDIA_EXTRACTOR_PROXY";
inline constexpr auto playbackProxyVariable = "STREAMING_MEDIA_HTTP_PROXY";
inline constexpr auto playbackProxyError =
    "Invalid playback proxy or conflicting bypass/extractor proxy settings";

inline std::optional<QString> playbackProxy(const QProcessEnvironment &env) {
  const auto value = env.value(playbackProxyVariable);
  if (value.isEmpty())
    return QString{};
  const QUrl url(value, QUrl::StrictMode);
  // FFmpeg can log its own options, and does not implement SOCKS here.
  if (!url.isValid() || url.scheme() != "http" || url.host().isEmpty() ||
      url.port() <= 0 || url.authority().contains('@') ||
      (!url.path().isEmpty() && url.path() != "/") || url.hasQuery() ||
      url.hasFragment() || !env.value("no_proxy").isEmpty() ||
      !env.value("NO_PROXY").isEmpty())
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
// This option builder is only for validated direct network inputs.
inline QString playbackOptions(const QString &options, const QString &proxy) {
  if (proxy.isEmpty())
    return options;
  return "protocol_whitelist=https,tcp,tls,httpproxy http_proxy=" + proxy;
}
