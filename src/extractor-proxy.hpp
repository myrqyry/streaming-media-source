#pragma once
#include <QProcessEnvironment>
#include <QUrl>
#include <optional>

// Explicit opt-in for yt-dlp children only. Do not change OBS's process
// environment or imply that the independent decoder is tunneled.
inline constexpr auto extractorProxyVariable =
    "STREAMING_MEDIA_EXTRACTOR_PROXY";
inline constexpr auto extractorProxyError =
    "Invalid extractor proxy; use an HTTP or SOCKS5 URL with an explicit port";

inline std::optional<QProcessEnvironment>
extractorEnvironment(QProcessEnvironment base, const QString &value) {
  if (value.isEmpty())
    return base;
  const QUrl url(value, QUrl::StrictMode);
  const auto scheme = url.scheme().toLower();
  if (!url.isValid() || url.host().isEmpty() || url.port() <= 0 ||
      (scheme != "http" && scheme != "socks5" && scheme != "socks5h") ||
      (!url.path().isEmpty() && url.path() != "/") || url.hasQuery() ||
      url.hasFragment())
    return std::nullopt;
  for (const auto *key :
       {"http_proxy", "https_proxy", "all_proxy", "no_proxy", "HTTP_PROXY",
        "HTTPS_PROXY", "ALL_PROXY", "NO_PROXY", extractorProxyVariable})
    base.remove(key);
  const auto address = QString::fromLatin1(url.toEncoded());
  base.insert("http_proxy", address);
  base.insert("https_proxy", address);
  return base;
}

inline std::optional<QProcessEnvironment> extractorEnvironment() {
  return extractorEnvironment(QProcessEnvironment::systemEnvironment(),
                              qEnvironmentVariable(extractorProxyVariable));
}
