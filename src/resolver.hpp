#pragma once
#include <QByteArray>
#include <QJsonObject>
#include <QList>
#include <QString>
#include <memory>
#include <array>
#include <optional>
class OwnedMediaTemp;
struct PlaylistLease;
struct IndexedManifest;
enum class MediaProvider {
  Unknown,
  YouTube,
  Twitch,
  Kick,
  SoundCloud,
  Bandcamp,
  TikTok
};
MediaProvider mediaProvider(const QString &url);
class QUrl;
// Immutable provider routing policy. Format selection remains explicit.
struct ProviderSpec {
  MediaProvider id;
  const char *displayName;
  bool audioOnly;
  QString (*canonicalize)(const QString &);
  QString (*extractor)(const QString &);
  QString (*extractorKey)(const QString &);
  bool (*mediaHost)(const QUrl &);
  bool (*thumbnailHost)(const QUrl &);
  QString (*label)(const QUrl &);
};
const std::array<ProviderSpec,6> &providerRegistry();
const ProviderSpec *providerSpec(MediaProvider provider);
QString providerLabel(const QString &url);
QString canonicalKickUrl(const QString &url);
QString canonicalProviderUrl(const QString &url);
QString providerExtractor(const QString &url);
QString providerExtractorKey(const QString &url);
bool validLivePlaylist(const QByteArray &body, MediaProvider provider);
QByteArray normalizeFinitePlaylist(const QByteArray &body, const QString &base,
                                   MediaProvider provider);
QString canonicalTwitchUrl(const QString &url);
QString twitchExtractor(const QString &url);
QString twitchExtractorKey(const QString &url);
QByteArray normalizeTwitchVodPlaylist(const QByteArray &body,
                                      const QString &base);
struct TwitchVodSlice {
  QByteArray manifest;
  qint64 startMs = 0, durationMs = 0;
};
TwitchVodSlice sliceFinitePlaylist(const QByteArray &normalized,
                                   qint64 targetMs, bool allowTs);
TwitchVodSlice sliceTwitchFmp4Playlist(const QByteArray &normalized,
                                       qint64 targetMs);
bool validTwitchLivePlaylist(const QByteArray &body);
enum class MediaFailureKind { Other, UnavailableItem };
struct Media {
  QString title, direct, manifest, error, videoUrl, audioUrl;
  QByteArray videoPlaylist, audioPlaylist;
  QJsonObject info;
  std::shared_ptr<OwnedMediaTemp> temporaryMedia;
  QString localFile;
  std::shared_ptr<const PlaylistLease> playlistLease;
  QString playbackProxy, directDemuxer; // Ephemeral proxy route and pinned container.
  // Unset preserves the existing recovery policy for format/probe failures.
  std::optional<bool> retryResolution;
  MediaFailureKind failureKind = MediaFailureKind::Other;
  bool live = false;
  bool hlsDirect = false;
  bool segmentVod = false;
  std::shared_ptr<const IndexedManifest> indexedManifest;
  bool cachedSeek = false;
  qint64 segmentStartMs = 0, segmentDurationMs = 0;
};
bool validYoutube(const QString &url);
bool validMediaUrl(const QString &url,
                   MediaProvider provider = MediaProvider::YouTube);
Media parseMedia(const QByteArray &json,
                 MediaProvider provider = MediaProvider::YouTube);
#include <functional>
Media selectMedia(const QByteArray &json, int maxHeight,
                  const std::function<bool(const QString &, bool)> &probe,
                  MediaProvider provider = MediaProvider::YouTube,
                  bool directOnly = false);
bool validVodPlaylist(const QByteArray &body);

Media selectAudioMedia(const QByteArray &json,
                       const std::function<bool(const QString &, bool)> &probe,
                       MediaProvider provider, bool directOnly = false);
bool audioOnlyProvider(MediaProvider provider);

constexpr qint64 TikTokDownloadLimit = 64LL * 1024 * 1024;
struct TikTokDownloadCandidate {
  QString formatId, downloadSelector;
  qint64 expectedBytes = 0;
};
QList<TikTokDownloadCandidate> tiktokDownloadCandidates(const QByteArray &json,
                                                        int maxHeight);
