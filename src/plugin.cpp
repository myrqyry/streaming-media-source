#ifndef STREAMING_MEDIA_CORE_ONLY
#include "async-image-source.hpp"
#include "media-dock.hpp"
#include "media-websocket.hpp"
#endif
#include <QCoreApplication>
#include <QImage>
#include "audio-handoff.hpp"
#include "media-queue.hpp"
#include "media-recovery.hpp"
#include "playback-health.hpp"
#include "media-runtime.hpp"
#include "extractor-proxy.hpp"
#include "indexed-seek.hpp"
#include "lookahead.hpp"
#include "playlist-server.hpp"
#include "playlist-import.hpp"
#include "playlist-metadata.hpp"
#include "preview-frame.hpp"
#include "resolver.hpp"
#include "resume-bookmark.hpp"
#include "runtime-update.hpp"
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QProcess>
#include "process-runner.hpp"
#include <QStandardPaths>
#include <QStorageInfo>
#include <QStringList>
#include "owned-media-temp.hpp"
#include <QUuid>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <graphics/vec4.h>
#include <mutex>
#include <obs-module.h>
#include <optional>
#include <thread>
OBS_DECLARE_MODULE()
MODULE_EXPORT const char *obs_module_description(void) {
  return "Streaming Media: native internet media playback";
}
namespace {
std::mutex playlistServerMutex;
std::shared_ptr<PlaylistServer> playlistServer;
std::shared_ptr<PlaylistServer> modulePlaylistServer() {
  std::lock_guard<std::mutex> lock(playlistServerMutex);
  return playlistServer;
}
struct Request {
  QString url;
  int height = 1080;
  bool hw = true;
  int speed = 100;
  int buffer = 8;
  bool restart = false;
  bool recover = true, recoverClockStalls = false;
  bool resumeOnStartup = true, startupPaused = false, startupRestore = false;
  int64_t resumeMs = 0;
  uint64_t id = 0;
  std::shared_ptr<const IndexedManifest> indexedManifest;
  uint64_t lookaheadToken = 0;
};
struct QueueCommand {
  QString op, url;
  int row = -1, target = -1;
  QString requestId;
  QString expectedQueue; // Checked local host command, empty for legacy callers.
  bool moderation = false;
};
struct Result {
  Request req;
  Media media;
  bool prefetched = false;
  QByteArray prefetchRoute;
  QString prefetchEngine;
};
static QString bundlePath() {
  char *path = obs_module_file("runtime");
  auto result = QString::fromUtf8(path ? path : "");
  bfree(path);
  return result;
}
static QString managedPath() {
  char *path = obs_module_config_path("runtime");
  auto result = QString::fromUtf8(path ? path : "");
  bfree(path);
  return result;
}
static MediaRuntime runtime() {
#ifdef STREAMING_MEDIA_CORE_ONLY
  // Host owns its configuration; never adopt OBS's managed runtime directory.
  auto engine = findMediaRuntime(bundlePath(), {}, false);
  return engine.ready() ? engine : findMediaRuntime({}, {}, true);
#else
  return selectMediaRuntime(bundlePath(), managedPath());
#endif
}
struct Source {
  obs_source_t *parent = nullptr, *child = nullptr;
  const bool audioOnly;
  bool chromaSelected=false; // immutable after source creation
  std::atomic<bool> chromaRequested{false};
  std::atomic<uint64_t> audioSeen{0};
  OwnedMediaTemp temp;
  std::shared_ptr<PlaylistServer> playlists;
  std::shared_ptr<OwnedMediaTemp> activeCache;
  std::shared_ptr<const PlaylistLease> activePlaylist;
  QList<std::shared_ptr<const PlaylistLease>> retiredPlaylists;
  QList<std::shared_ptr<OwnedMediaTemp>> retiredCaches;
  std::atomic<bool> closing{false}, accept{false}, loading{false},
      failed{false}, finished{false};
  std::atomic<int64_t> finalDuration{0}, kickClipReportedDuration{0};
  std::atomic<uint32_t> videoWidth{0}, videoHeight{0};
  std::atomic<bool> decoderEnded{false}, decoderUpdated{false};
  bool waitingDecoder = false;
  std::unique_ptr<AudioHandoff> audioHandoff;
  std::atomic<uint64_t> epoch{0};
  // Graphics resources belong to the video tick; UI only requests a
  // generation and copies a small published image, never renders directly.
  std::atomic<uint64_t> previewRequest{0};
  std::atomic<int64_t> previewRequestTime{0};
  std::mutex previewMutex;
  uint64_t previewGeneration = 0, captureGeneration = 0;
  QImage capturedPreview;
  gs_texrender_t *previewRender = nullptr;
  gs_stagesurf_t *previewStage = nullptr;
  QSize captureSize;
  int capturePhase = 0;
  int64_t previewRetryAt = 0;
  std::mutex mutex;
  std::condition_variable cv;
  Request current;
  // Only the observed, confirmed media position is saved. Protected by
  // mutex and tagged to the actual decoder generation/selected URL.
  ResumeBookmark bookmark;
  QString bookmarkUrl;
  uint64_t bookmarkEpoch = 0;
  std::atomic<bool> desiredPaused{false}, startupHold{false};
  std::atomic<bool> skipInitialActivation{false};
  bool holdIssued = false, restoringStartup = false;
  int64_t seekIssuedAt = 0, holdStableSince = 0, holdPosition = -1;
  QString sourceIdentity() const {
    return QString::fromUtf8(obs_source_get_uuid(parent));
  }
  void saveBookmark(obs_data_t *settings) {
    std::lock_guard<std::mutex> lock(mutex);
    const auto url =
        QString::fromUtf8(obs_data_get_string(settings, "url")).trimmed();
    const auto value = obs_data_get_bool(settings, "resume_on_startup") &&
                               !url.isEmpty() && url == bookmarkUrl
                           ? encodeResume(sourceIdentity(), url, bookmark)
                           : QString{};
    // OBS Properties compares the entire public settings JSON against the
    // snapshot taken when the dialog opened. Runtime transport state is
    // not a user edit. OBS serializes private_settings alongside settings.
    auto *privateSettings = obs_source_get_private_settings(parent);
    if (privateSettings) {
      obs_data_set_string(privateSettings, "resume_bookmark", qPrintable(value));
      obs_data_release(privateSettings);
    }
  }
  void markStopped() {
    std::lock_guard<std::mutex> lock(mutex);
    bookmarkUrl = current.url;
    bookmark = {ResumeMode::Stopped, 0};
    bookmarkEpoch = 0;
  }
  void observeBookmark(uint64_t gen, int64_t pos, bool live) {
    std::lock_guard<std::mutex> lock(mutex);
    if (bookmarkEpoch != gen || epoch != gen || bookmarkUrl != current.url)
      return;
    bookmark = {desiredPaused && !live ? ResumeMode::Paused
                                       : ResumeMode::Playing,
                live ? 0 : std::max<int64_t>(0, pos)};
  }
  std::optional<Request> pending;
  obs_data_t *deferredUpdate = nullptr;
  bool deferredBookmarkRestore = false;
  std::optional<Result> result;
  struct LookaheadJob { Request req; LookaheadKey key; };
  struct LookaheadReady { LookaheadKey key; Media media; qint64 resolvedAt; };
  std::optional<LookaheadJob> lookaheadPending;
  std::optional<LookaheadKey> lookaheadAttempt;
  std::optional<LookaheadReady> lookaheadReady;
  std::atomic<uint64_t> lookaheadToken{0};
  std::atomic<qint64> prefetchedOpeningDeadline{0};
  qint64 nextLookaheadCheck = 0; // video tick only
  void invalidateLookaheadLocked() {
    ++lookaheadToken;
    lookaheadPending.reset();
    lookaheadAttempt.reset();
    lookaheadReady.reset();
  }
  void invalidateLookahead() {
    std::lock_guard<std::mutex> lock(mutex);
    invalidateLookaheadLocked();
  }
  bool resolutionCancelled(const Request &r) const {
    return closing || epoch != r.id ||
      (r.lookaheadToken && lookaheadToken != r.lookaheadToken);
  }
  std::optional<LookaheadKey> lookaheadKey(const Request &r, uint64_t generation) {
    const auto route = indexedSeekRoute(QProcessEnvironment::systemEnvironment());
    if (!route) return {};
    auto engine = runtime();
    if (!engine.ready()) return {};
    return LookaheadKey{r.url,r.height,r.hw,r.speed,r.buffer,audioOnly,*route,
        engine.extractor+"\n"+engine.js+"\n"+engine.engine,generation};
  }

  std::thread worker;
  QString title, error, mediaInfo;
  // Applied settings and static status are copied under the same mutex.
  // Compare on read instead of relying on every writer to bump a counter.
  struct DockStatic {
    QString url, queue, title, error, info;
    bool autoplay = false;
    int repeat = 0;
    uint32_t width = 0, height = 0;
    bool operator==(const DockStatic &o) const {
      return url == o.url && queue == o.queue && title == o.title &&
             error == o.error && info == o.info && autoplay == o.autoplay &&
             repeat == o.repeat && width == o.width && height == o.height;
    }
  };
  QString dockUrl, dockQueue;
  bool dockAutoplay = false;
  int dockRepeat = 0;
  DockStatic lastDockStatic;
  int64_t dockRevision = 0;
  std::deque<QueueCommand> commands;
  QHash<QString, QString> requestResults;
  QStringList requestOrder;
  enum obs_media_state lastChildState = OBS_MEDIA_STATE_NONE;
  bool played = false, sessionLive = false;
  VodProgress progress;
  RecoveryPlan recovery;
  // All three fields are guarded by mutex. A failure ticket is consumed
  // once on the video tick, after manual commands and current settings.
  struct SkipTicket { uint64_t generation; QString url; };
  std::optional<SkipTicket> skipFailure, skipContinuation;
  std::optional<SkipTicket> endContinuation;
  int consecutiveSkips = 0;
  static constexpr int maxConsecutiveSkips = 3;
  PlaybackHealth playbackHealth;
  SeekActivity seekActivity;
  std::atomic<uint64_t> healthSeekSerial{0};
  bool retryStartupRestore = false;
  VodClock vodClock;
  std::atomic<bool> finiteHlsClock{false};
  std::atomic<bool> segmentVod{false}, segmentSeeking{false},
      segmentPaused{false};
  std::atomic<int64_t> segmentStart{0}, segmentDuration{0};
  std::optional<std::pair<uint64_t, int64_t>> pendingSegmentSeek;
  std::shared_ptr<const IndexedManifest> activeIndexed; // guarded by mutex
  std::atomic<bool> cachedSeekOpening{false};
  std::atomic<bool> resumeGate{false};
  int64_t resumeTarget = 0, resumeDeadline = 0;
  bool resumeIssued = false;
  static int64_t nowMs() {
    return std::chrono::duration_cast<std::chrono::milliseconds>(
               std::chrono::steady_clock::now().time_since_epoch())
        .count();
  }
  int64_t lastDuration = 0;
  explicit Source(obs_source_t *s)
      : parent(s),
        audioOnly(QString::fromUtf8(obs_source_get_unversioned_id(s)) ==
                  "streaming_media_audio"),
        temp(OwnedMediaTemp::Kind::Manifest),
        playlists(modulePlaylistServer()) {}
  ~Source() {
    accept = false;
    closing = true;
    epoch++;
    cv.notify_all();
    if (child) {
      signal_handler_disconnect(obs_source_get_signal_handler(child),
                                "media_ended", childEnded, this);
      signal_handler_disconnect(obs_source_get_signal_handler(child), "update",
                                childUpdated, this);
      obs_source_remove_audio_capture_callback(child, audio, this);
    }
    if (audioHandoff)
      audioHandoff->stop();
    if (worker.joinable())
      worker.join();
    if (deferredUpdate)
      obs_data_release(deferredUpdate);
    obs_enter_graphics();
    destroyPreviewGraphics();
    obs_leave_graphics();
    if (child) {
      obs_source_remove_active_child(parent, child);
      obs_source_release(child);
    }
  }
  static void childUpdated(void *data, calldata_t *) {
    static_cast<Source *>(data)->decoderUpdated = true;
  }
  static void childEnded(void *data, calldata_t *) {
    auto s = static_cast<Source *>(data);
    if (s->accept)
      s->decoderEnded = true;
  }
  static void audio(void *data, obs_source_t *, const struct audio_data *a,
                    bool muted) {
    auto s = static_cast<Source *>(data);
    if (!s->accept || muted || !a->frames)
      return;
    obs_audio_info info{};
    if (!obs_get_audio_info(&info))
      return;
    auto gen = s->epoch.load();
    if (s->accept && s->audioOnly)
      s->audioSeen = gen;
    if (s->accept && !s->resumeGate && s->audioHandoff)
      s->audioHandoff->push(a->data, a->frames, a->timestamp,
                            info.samples_per_sec, info.speakers, gen);
  }
  void forwardAudio(const AudioPacket &p) {
    if (closing || !accept || resumeGate || p.generation != epoch)
      return;
    obs_source_audio out{};
    out.frames = p.frames;
    out.timestamp = p.timestamp;
    out.samples_per_sec = p.rate;
    out.speakers = p.speakers;
    out.format = AUDIO_FORMAT_FLOAT_PLANAR;
    auto channels = get_audio_channels(p.speakers);
    for (size_t i = 0; i < channels; ++i)
      out.data[i] = reinterpret_cast<const uint8_t *>(p.planes[i].data());
    obs_source_output_audio(parent, &out);
  }
  void clearChild() {
    if (!child)
      return;
    obs_source_media_stop(child);
    // Clear the remote input as well: native FFmpeg otherwise reconnects after
    // EOF.
    auto blank = obs_data_create();
    obs_data_set_bool(blank, "is_local_file", false);
    obs_data_set_string(blank, "input", "");
    obs_data_set_string(blank, "local_file", "");
    if (activeCache)
      retiredCaches.append(std::move(activeCache));
    if (activePlaylist) {
      retiredPlaylists.append(std::move(activePlaylist));
      while (retiredPlaylists.size() > 2)
        retiredPlaylists.removeFirst();
    }
    obs_source_update(child, blank);
    obs_data_release(blank);
  }
  void cancel(bool preserveRecovery = false, bool preserveSkip = false) {
    accept = false;
    resumeGate = false;
    resumeTarget = 0;
    resumeDeadline = 0;
    resumeIssued = false;
    startupHold = false;
    holdIssued = false;
    restoringStartup = false;
    seekIssuedAt = holdStableSince = 0;
    holdPosition = -1;
    if (!preserveRecovery) {
      recovery.reset();
      retryStartupRestore = false;
    }
    auto gen = ++epoch;
    seekActivity.clear();
    if (audioHandoff)
      audioHandoff->reset(gen);
    decoderEnded = false;
    decoderUpdated = false;
    waitingDecoder = false;
    audioSeen = 0;
    videoWidth = 0;
    videoHeight = 0;
    loading = false;
    failed = false;
    finished = false;
    finalDuration = 0;
    kickClipReportedDuration = 0;
    progress.reset();
    finiteHlsClock = false;
    segmentVod = false;
    segmentSeeking = false;
    cachedSeekOpening = false;
    prefetchedOpeningDeadline = 0;
    segmentPaused = false;
    segmentStart = 0;
    segmentDuration = 0;
    vodClock.reset();
    lastDuration = 0;
    played = false;
    lastChildState = OBS_MEDIA_STATE_NONE;
    {
      std::lock_guard<std::mutex> l(mutex);
      invalidateLookaheadLocked();
      skipFailure.reset();
      if (!preserveSkip)
        consecutiveSkips = 0;
      // A deferred automatic settings update may still arrive after Stop.
      // Keep its epoch-tagged continuation until update consumes it.
      pending.reset();
      pendingSegmentSeek.reset();
      activeIndexed.reset();
      result.reset();
      title.clear();
      mediaInfo.clear();
      error.clear();
    }
    clearChild();
  }
  void queue(Request req, bool retry = false, bool segmentManual = false,
             bool allowCachedSeek = true, bool preserveSkip = false,
             std::optional<Media> prepared = {},
             std::optional<LookaheadKey> preparedKey = {}) {
    req.indexedManifest.reset();
    req.lookaheadToken = 0;
    if (allowCachedSeek && segmentManual && segmentVod && accept && !resumeGate) {
      std::lock_guard<std::mutex> lock(mutex);
      req.indexedManifest = activeIndexed;
    }
    bool hold =
        req.startupPaused || ((segmentManual || retry) && desiredPaused.load());
    cancel(retry, preserveSkip || retry);
    segmentSeeking = segmentManual;
    segmentPaused = hold;
    desiredPaused = hold;
    startupHold = hold && !segmentManual;
    restoringStartup = req.startupRestore;
    holdIssued = false;
    resumeTarget = req.resumeMs;
    resumeGate = resumeTarget > 0 || segmentManual || startupHold;
    if (req.url.isEmpty()) {
      std::lock_guard<std::mutex> lock(mutex);
      bookmarkUrl.clear();
      bookmarkEpoch = 0;
      return;
    }
    if (!validSourceMediaUrl(req.url, audioOnly)) {
      fail(audioOnly
               ? "Use a public YouTube video, SoundCloud or Bandcamp track URL"
               : "Use an HTTPS YouTube, Twitch, Kick or TikTok video URL");
      blog(LOG_WARNING, "[streaming-media] Unsupported source URL");
      std::lock_guard<std::mutex> lock(mutex);
      bookmarkUrl.clear();
      bookmarkEpoch = 0;
      return;
    }
    req.id = ++epoch;
    if (audioHandoff)
      audioHandoff->reset(req.id);
    loading = true;
    {
      std::lock_guard<std::mutex> l(mutex);
      bookmarkUrl = req.url;
      bookmarkEpoch = req.id;
      if (!retry && !segmentManual)
        bookmark = {hold ? ResumeMode::Paused : ResumeMode::Playing,
                    req.resumeMs};
      if (prepared && preparedKey) {
        result = Result{req,std::move(*prepared),true,preparedKey->route,preparedKey->engine};
        blog(LOG_DEBUG, "[streaming-media] Lookahead reused resolved next item");
      } else {
        pending = req;
      }
    }
    cv.notify_one();
  }
  Media downloadTikTok(const Request &r, const MediaRuntime &engine,
                       const QByteArray &metadata) {
    Media m;
    m.error = "No reachable public TikTok MP4; temporary download unavailable";
    const auto environment = extractorEnvironment();
    if (!environment) {
      m.error = extractorProxyError;
      m.retryResolution = false;
      return m;
    }
    auto root = QJsonDocument::fromJson(metadata).object();
    auto canonical = canonicalProviderUrl(r.url);
    if (root.value("id").toString() != canonical.section('/', -1))
      return m;
    auto candidates = tiktokDownloadCandidates(metadata, r.height);
    if (candidates.isEmpty())
      return m;
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(45);
    for (const auto &candidate : candidates) {
      if (closing || epoch != r.id ||
          std::chrono::steady_clock::now() >= deadline)
        return m;
      auto cache = std::make_shared<OwnedMediaTemp>(OwnedMediaTemp::Kind::Clip);
      if (!cache->isValid() || QStorageInfo(cache->path()).bytesAvailable() <
                                   2 * TikTokDownloadLimit)
        return m;
      auto path = cache->filePath("clip.mp4");
      QProcess downloader;
      configureOwnedProcess(downloader);
      downloader.setProcessEnvironment(*environment);
      downloader.setProgram(engine.extractor);
      downloader.setArguments({"--ignore-config",
                               "--no-playlist",
                               "--use-extractors",
                               "tiktok",
                               "--no-progress",
                               "--no-warnings",
                               "--no-part",
                               "--no-mtime",
                               "--no-continue",
                               "--socket-timeout",
                               "8",
                               "--retries",
                               "0",
                               "--max-filesize",
                               QString::number(TikTokDownloadLimit),
                               "-f",
                               candidate.downloadSelector,
                               "-o",
                               path,
                               "--",
                               canonical});
      downloader.setStandardOutputFile(QProcess::nullDevice());
      downloader.setStandardErrorFile(QProcess::nullDevice());
      downloader.start();
      if (!downloader.waitForStarted(1500)) {
        killOwnedProcess(downloader);
        downloader.waitForFinished(1000);
        continue;
      }
      bool aborted = false;
      while (downloader.state() != QProcess::NotRunning) {
        downloader.waitForFinished(50);
        if (closing || epoch != r.id ||
            std::chrono::steady_clock::now() >= deadline ||
            QFileInfo(path).size() > TikTokDownloadLimit) {
          killOwnedProcess(downloader);
          downloader.waitForFinished(1000);
          aborted = true;
          break;
        }
      }
      if (aborted || closing || epoch != r.id)
        return m;
      QFileInfo file(path);
      if (downloader.exitStatus() != QProcess::NormalExit ||
          downloader.exitCode() != 0 || !file.isFile() || file.isSymLink() ||
          file.size() != candidate.expectedBytes ||
          file.size() > TikTokDownloadLimit)
        continue;
      QFile mp4(path);
      if (!mp4.open(QIODevice::ReadOnly) || mp4.read(12).mid(4, 4) != "ftyp")
        continue;
      mp4.close();
      m.info = normalizedMediaInfo(root, MediaProvider::TikTok);
      m.title = m.info.value("title").toString();
      m.localFile = path;
      m.temporaryMedia = std::move(cache);
      m.error.clear();
      return m;
    }
    return m;
  }
  Media resolve(const Request &r) {
    Media m;
    auto engine = runtime();
    if (!engine.ready()) {
#ifdef STREAMING_MEDIA_CORE_ONLY
      m.error = "Media engine missing; configure the Streaming Media Core runtime";
#else
      m.error = "Media engine missing; open Media engine options in the "
                "Streaming Media dock";
#endif
      m.retryResolution = false;
      return m;
    }
    const auto base = QProcessEnvironment::systemEnvironment();
    const auto proxy = playbackProxy(base);
    if (!proxy) {
      m.error = playbackProxyError;
      m.retryResolution = false;
      return m;
    }
    const auto environment = extractorEnvironment(
        base, proxy->isEmpty() ? base.value(extractorProxyVariable) : *proxy);
    if (!environment) {
      m.error = extractorProxyError;
      m.retryResolution = false;
      return m;
    }
    const auto seekRoute = indexedSeekRoute(base);
    if (r.lookaheadToken && !seekRoute) {
      m.error = "Lookahead route changed";
      return m;
    }
    if (r.indexedManifest && seekRoute) {
      const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(3);
      const auto provider = mediaProvider(r.url);
      auto cached = reuseIndexedManifest(r.indexedManifest, r.url, r.height, audioOnly,
          *seekRoute, nowMs(), r.resumeMs, [&](const QString &url) {
            return !probeMediaHttps(url, false, deadline,
                [&]{return resolutionCancelled(r);}, provider).isEmpty();
          });
      if (cached) {
        blog(LOG_DEBUG, "[streaming-media] Reusing validated indexed HLS snapshot");
        return std::move(*cached);
      }
      if (resolutionCancelled(r)) {
        m.error = "Media engine resolution cancelled";
        m.retryResolution = false;
        return m;
      }
      blog(LOG_DEBUG, "[streaming-media] Indexed snapshot unavailable; resolving fresh media");
    }
    QStringList args = {"--ignore-config",
                        "--no-playlist",
                        "--no-warnings",
                        "--no-progress",
                        "--socket-timeout",
                        "10",
                        "--retries",
                        "1",
                        "-J"};
    args << "--no-js-runtimes" << "--js-runtimes"
         << (engine.engine + ":" + engine.js);
    auto provider = mediaProvider(r.url);
    auto twitch = canonicalProviderUrl(r.url);
    if (provider != MediaProvider::YouTube) {
      // Disable the generic/other-site extractors for this trusted route.
      args << "--use-extractors" << providerExtractor(twitch);
    }
    args << "--" << (provider != MediaProvider::YouTube ? twitch : r.url);
    blog(LOG_INFO, "[streaming-media] Media engine: %s (%s)",
         engine.updated        ? "updated"
         : engine.bundled      ? "bundled"
         : engine.userProvided ? "user-provided"
                               : "system",
         qPrintable(engine.engine));
    auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(r.lookaheadToken ? 12 : 45);
    auto run = runBoundedProcess(engine.extractor, args, deadline,
                                 16 * 1024 * 1024, 64 * 1024,
                                 [&] { return resolutionCancelled(r); }, *environment);
    if (run.state == ProcessState::StartFailed) {
      m.error = "Cannot launch yt-dlp";
      m.retryResolution = false;
      return m;
    }
    if (run.state == ProcessState::Cancelled ||
        run.state == ProcessState::TimedOut ||
        run.state == ProcessState::OutputLimit) {
      m.error = run.state == ProcessState::OutputLimit
                    ? "Media engine response too large"
                    : run.state == ProcessState::TimedOut
                          ? "Media engine resolution timed out"
                          : "Media engine resolution cancelled";
      m.retryResolution = run.state == ProcessState::TimedOut &&
                          !resolutionCancelled(r);
      return m;
    }
    if (run.state != ProcessState::Exited || run.exitCode != 0) {
      const auto failure = classifyExtractorFailure(run.diagnostics);
      m.error = failure.message;
      m.retryResolution = failure.retryable;
      if (run.state == ProcessState::Exited)
        m.failureKind = failure.kind;
      return m;
    }
    const auto &output = run.output;
    if (provider == MediaProvider::TikTok && !audioOnly)
      return downloadTikTok(r, engine, output);
    if (audioOnly) {
      QHash<QString, TwitchVodSlice> slices;
      QHash<QString, QByteArray> normalizedSnapshots;
      auto selected = selectAudioMedia(
          output,
          [&](const QString &url, bool hls) {
            if (resolutionCancelled(r) ||
                std::chrono::steady_clock::now() > deadline)
              return false;
            QString effective;
            auto body = probeMediaHttps(
                url, hls, deadline, [&] { return resolutionCancelled(r); },
                provider, &effective, *proxy);
            if (!hls)
              return !body.isEmpty();
            auto normalized =
                normalizeFinitePlaylist(body, effective, provider);
            auto slice = sliceFinitePlaylist(normalized, r.resumeMs, false);
            if (slice.manifest.isEmpty())
              return false;
            slices.insert(url, slice);
            normalizedSnapshots.insert(url, normalized);
            return true;
          },
          provider, !proxy->isEmpty());
      if (selected.error.isEmpty() && selected.hlsDirect) {
        auto slice = slices.value(selected.direct);
        selected.manifest = QString::fromUtf8(slice.manifest);
        selected.segmentVod = true;
        selected.segmentStartMs = slice.startMs;
        selected.segmentDurationMs = slice.durationMs;
      }
      selected.playbackProxy = *proxy;
      if (seekRoute)
        selected.indexedManifest = makeIndexedManifest(selected,
            normalizedSnapshots.value(selected.direct), r.url, r.height, audioOnly,
            false, *seekRoute, nowMs());
      return selected;
    }
    QHash<QString, QByteArray> snapshots;
    bool finiteHls = providerExtractor(twitch) == "twitch:vod" ||
                     providerExtractor(twitch) == "kick:vod" ||
                     providerExtractor(twitch) == "kick:clip";
    if (provider != MediaProvider::YouTube &&
        QJsonDocument::fromJson(output)
                .object()
                .value("extractor_key")
                .toString() != providerExtractorKey(twitch)) {
      m.error = "Unexpected provider extractor";
      return m;
    }
    bool live =
        QJsonDocument::fromJson(output).object().value("is_live").toBool();
    // Only the existing validated finite YouTube snapshots are qualified for
    // loopback HTTP inheritance. Other providers retain direct-only mode.
    const bool proxyHls = !proxy->isEmpty() && loopbackHlsEnabled(base) &&
                          playlists && playlists->ready() &&
                          provider == MediaProvider::YouTube && !live;
    if (finiteHls && live) {
      m.error = "Recording is still live; use the channel URL";
      return m;
    }
    auto selected = selectMedia(
        output, r.height,
        [&](const QString &url, bool hls) {
          if (resolutionCancelled(r) ||
              std::chrono::steady_clock::now() > deadline)
            return false;
          QString effective;
          auto body = probeMediaHttps(
              url, hls, deadline, [&] { return resolutionCancelled(r); },
              provider, &effective, *proxy);
          if (!hls)
            return (provider == MediaProvider::Twitch ||
                    provider == MediaProvider::TikTok)
                       ? body.size() >= 12 && body.mid(4, 4) == "ftyp"
                       : !body.isEmpty();
          if (finiteHls) {
            auto snapshot = normalizeFinitePlaylist(body, effective, provider);
            if (snapshot.isEmpty())
              return false;
            snapshots.insert(url, snapshot);
            return true;
          }
          if (provider != MediaProvider::YouTube)
            return live && validLivePlaylist(body, provider);
          if (live)
            return body.startsWith("#EXTM3U");
          if (!validVodPlaylist(body))
            return false;
          snapshots.insert(url, body);
          return true;
        },
        provider, !proxy->isEmpty() && !proxyHls);
    if (finiteHls && selected.error.isEmpty()) {
      auto snapshot = snapshots.value(selected.direct);
      if (snapshot.contains("#EXT-X-MAP:") ||
          providerExtractor(twitch) == "kick:vod") {
        auto slice = sliceFinitePlaylist(snapshot, r.resumeMs,
                                         provider == MediaProvider::Kick);
        if (slice.manifest.isEmpty()) {
          selected.error = "Unsupported indexed HLS playlist";
          return selected;
        }
        snapshot = slice.manifest;
        selected.segmentVod = true;
        selected.segmentStartMs = slice.startMs;
        selected.segmentDurationMs = slice.durationMs;
      }
      selected.manifest = QString::fromUtf8(snapshot);
      if (selected.manifest.isEmpty())
        selected.error = "No validated finite HLS playlist";
    }
    if (!selected.live) {
      selected.videoPlaylist = snapshots.value(selected.videoUrl);
      selected.audioPlaylist = snapshots.value(selected.audioUrl);
    }
    if (proxyHls && selected.error.isEmpty() &&
        (!selected.manifest.isEmpty() || selected.hlsDirect)) {
      auto master = selected.manifest.toUtf8();
      if (!selected.videoPlaylist.isEmpty() && !selected.audioPlaylist.isEmpty()) {
        master.replace(selected.videoUrl.toUtf8(), "video.m3u8");
        master.replace(selected.audioUrl.toUtf8(), "audio.m3u8");
      } else if (selected.hlsDirect && master.isEmpty()) {
        master = snapshots.value(selected.direct);
      } else {
        master.clear();
      }
      selected.playlistLease = playlists->publish(
          master, selected.videoPlaylist, selected.audioPlaylist);
      if (!selected.playlistLease) {
        selected.error = "Cannot publish validated private HLS playlists";
        selected.retryResolution = false;
        return selected;
      }
    }
    selected.playbackProxy = *proxy;
    if (seekRoute)
      selected.indexedManifest = makeIndexedManifest(selected,
          snapshots.value(selected.direct), r.url, r.height, audioOnly,
          provider == MediaProvider::Kick, *seekRoute, nowMs());
    return selected;
  }
  void run() {
    while (!closing) {
      Request req;
      std::optional<LookaheadJob> speculative;
      {
        std::unique_lock<std::mutex> l(mutex);
        cv.wait(l, [&] { return closing || pending.has_value() || lookaheadPending.has_value(); });
        if (closing)
          return;
        if (pending) {
          req = *pending;
          pending.reset();
        } else {
          speculative = std::move(lookaheadPending);
          lookaheadPending.reset();
          req = speculative->req;
        }
      }
      if (resolutionCancelled(req)) continue;
      // Validate route and runtime identity on the worker before resolving.
      if (speculative) {
        auto key=lookaheadKey(req,req.id);
        if (!key || !(*key==speculative->key)) continue;
      }
      auto media = resolve(req);
      auto completedKey = speculative ? lookaheadKey(req,req.id) : std::nullopt;
      std::lock_guard<std::mutex> l(mutex);
      if (resolutionCancelled(req)) continue;
      if (!speculative) {
        result = Result{req, std::move(media)};
      } else if (completedKey) {
        const auto completedAt=nowMs();
        if (lookaheadResultUsable(media,speculative->key,*completedKey,completedAt,completedAt)) {
          lookaheadReady = LookaheadReady{speculative->key,std::move(media),completedAt};
          blog(LOG_DEBUG, "[streaming-media] Lookahead next item ready");
        }
      }
    }
  }
  void fail(const QString &message) {
    {
      std::lock_guard<std::mutex> l(mutex);
      error = message;
    }
    resumeGate = false;
    loading = false;
    failed = true;
  }
  bool scheduleRecovery(int64_t position, bool live) {
    bool enabled;
    {
      std::lock_guard<std::mutex> l(mutex);
      enabled = current.recover;
    }
    if (!recovery.schedule(nowMs(), position, live, enabled))
      return false;
    auto attempt = recovery.attempts();
    retryStartupRestore = restoringStartup;
    cancel(true, true);
    loading = true;
    {
      std::lock_guard<std::mutex> l(mutex);
      error = QString("Reconnecting · attempt %1 of 2").arg(attempt);
    }
    blog(LOG_INFO, "[streaming-media] Scheduling recovery attempt %d of 2",
         attempt);
    return true;
  }
  bool enqueue(QueueCommand cmd) {
    std::lock_guard<std::mutex> l(mutex);
    if (closing || commands.size() >= 64)
      return false;
    invalidateLookaheadLocked();
    commands.push_back(std::move(cmd));
    return true;
  }
  // Versioned local-only interface. Admission is not completion: the source's
  // existing tick owns all queue and settings mutations.
  static void discoverActions(void *, calldata_t *call) {
    calldata_set_string(call, "json",
        R"([{"id":"next","label":"Play next queued item"},{"id":"auto-advance-on","label":"Enable auto-advance"},{"id":"auto-advance-off","label":"Disable auto-advance"}])");
  }
  static void invokeAction(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    const auto id = QString::fromUtf8(calldata_string(call, "id"));
    QueueCommand cmd;
    if (id == "next")
      cmd.op = "next";
    else if (id == "auto-advance-on" || id == "auto-advance-off") {
      cmd.op = "autoplay";
      cmd.target = id == "auto-advance-on" ? 1 : 0;
    } else {
      calldata_set_bool(call, "accepted", false);
      return;
    }
    calldata_set_bool(call, "accepted", s->enqueue(std::move(cmd)));
  }
  static void commandProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    QueueCommand cmd;
    cmd.op = QString::fromUtf8(calldata_string(call, "op"));
    cmd.url = QString::fromUtf8(calldata_string(call, "url"));
    cmd.row = int(calldata_int(call, "row"));
    cmd.target = int(calldata_int(call, "target"));
    s->enqueue(std::move(cmd));
  }
#ifdef STREAMING_MEDIA_CORE_ONLY
  static QJsonObject queueSnapshot(const MediaQueue& q,const QString& url,bool autoAdvance) {
    return {{"current",url},{"items",QJsonArray::fromStringList(q.items())},{"autoAdvance",autoAdvance}};
  }
  // Publish an immutable control snapshot, not a cross-thread read of OBS's
  // mutable settings. The video-thread commit and receipt share this lock.
  QJsonObject publishedQueue;
  uint64_t queueRevision=0;
  void publishQueueLocked(const QJsonObject& value){
    if(value!=publishedQueue){publishedQueue=value;++queueRevision;}
  }
  static void queueStatusProc(void* data,calldata_t* call){
    auto s=static_cast<Source*>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    QJsonObject snapshot={{"queue",s->publishedQueue},{"revision",QString::number(s->queueRevision)}};
    calldata_set_string(call,"json",QJsonDocument(snapshot).toJson(QJsonDocument::Compact).constData());
  }
  static void checkedQueueProc(void *data, calldata_t *call) {
    auto s=static_cast<Source*>(data);
    QueueCommand cmd;
    cmd.op=QString::fromUtf8(calldata_string(call,"op"));
    cmd.url=QString::fromUtf8(calldata_string(call,"url"));
    cmd.row=int(calldata_int(call,"row"));cmd.target=int(calldata_int(call,"target"));
    cmd.expectedQueue=QString::fromUtf8(calldata_string(call,"expected"));
    calldata_set_string(call,"status","invalid");
    if(cmd.expectedQueue.isEmpty()||cmd.expectedQueue.size()>110000||
       !QJsonDocument::fromJson(cmd.expectedQueue.toUtf8()).isObject())return;
    const QStringList ops={"append","remove","move","clear","autoplay","load","play","next","shuffle"};
    if(!ops.contains(cmd.op))return;
    if((cmd.op=="append"||cmd.op=="load")&&!validSourceMediaUrl(cmd.url,s->audioOnly))return;
    std::lock_guard<std::mutex> lock(s->mutex);
    calldata_set_string(call,"status","busy");
    if(s->closing||s->commands.size()>=64)return;
    while(s->requestOrder.size()>=256){
      auto it=std::find_if(s->requestOrder.begin(),s->requestOrder.end(),[&](const QString& k){return s->requestResults.value(k)!="pending";});
      if(it==s->requestOrder.end())return;
      s->requestResults.remove(*it);s->requestOrder.erase(it);
    }
    cmd.requestId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    s->requestOrder.append(cmd.requestId);s->requestResults.insert(cmd.requestId,"pending");
    calldata_set_string(call,"requestId",qPrintable(cmd.requestId));
    s->invalidateLookaheadLocked();
    s->commands.push_back(std::move(cmd));
    calldata_set_string(call,"status","pending");
  }
#endif
  static void moderateProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    auto *settings = obs_source_get_settings(s->parent);
    const bool enabled = obs_data_get_bool(settings,"remote_requests") &&
                         obs_data_get_bool(settings,"remote_controls");
    obs_data_release(settings);
    calldata_set_string(call,"status",enabled?"invalid":"disabled");
    if (!enabled) return;
    QueueCommand cmd;
    cmd.op=QString::fromUtf8(calldata_string(call,"op"));
    const auto row=calldata_int(call,"row"), target=calldata_int(call,"target");
    const bool edit=cmd.op=="remove"||cmd.op=="move"||cmd.op=="clear";
    if (!edit && !QStringList{"play","pause","stop","restart","next",
                               "auto_advance_on","auto_advance_off"}.contains(cmd.op)) return;
    if (edit) {
      cmd.expectedQueue=QString::fromUtf8(calldata_string(call,"expected"));
      if (cmd.expectedQueue.size()>100000 || cmd.expectedQueue.isEmpty()) return;
      auto doc=QJsonDocument::fromJson(cmd.expectedQueue.toUtf8());
      if (!doc.isArray() || doc.array().size()>100) return;
      for(auto item:doc.array()) if(!item.isString() || item.toString().size()>2048) return;
      cmd.expectedQueue=QString::fromUtf8(doc.toJson(QJsonDocument::Compact));
      if (cmd.op!="clear" && (row<0||row>=100)) return;
      if (cmd.op=="move" && (target<0||target>=100||target==row)) return;
      cmd.row=int(row);cmd.target=int(target);
    }
    cmd.moderation=true;
    std::lock_guard<std::mutex> lock(s->mutex);
    calldata_set_string(call,"status","busy");
    if(s->closing||s->commands.size()>=64)return;
    while(s->requestOrder.size()>=256){
      auto it=std::find_if(s->requestOrder.begin(),s->requestOrder.end(),[&](const QString &id){return s->requestResults.value(id)!="pending";});
      if(it==s->requestOrder.end())return;
      s->requestResults.remove(*it);s->requestOrder.erase(it);
    }
    cmd.requestId=QUuid::createUuid().toString(QUuid::WithoutBraces);
    s->requestOrder.append(cmd.requestId);
    s->requestResults.insert(cmd.requestId,"pending");
    calldata_set_string(call,"requestId",qPrintable(cmd.requestId));
    s->invalidateLookaheadLocked();
    s->commands.push_back(std::move(cmd));
    calldata_set_string(call,"status","pending");
  }
  static void submitProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    auto url = QString::fromUtf8(calldata_string(call, "url")).trimmed();
    auto settings = obs_source_get_settings(s->parent);
    bool enabled = obs_data_get_bool(settings, "remote_requests");
    obs_data_release(settings);
    QString status;
    if (!enabled)
      status = "disabled";
    else if (!validSourceMediaUrl(url, s->audioOnly))
      status = "invalid_url";
    else {
      std::lock_guard<std::mutex> l(s->mutex);
      if (s->closing || s->commands.size() >= 64)
        status = "busy";
      else {
        auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
        while (s->requestOrder.size() >= 256) {
          auto it =
              std::find_if(s->requestOrder.begin(), s->requestOrder.end(),
                           [&](const QString &k) {
                             return s->requestResults.value(k) != "pending";
                           });
          if (it == s->requestOrder.end())
            break;
          s->requestResults.remove(*it);
          s->requestOrder.erase(it);
        }
        s->requestOrder.append(id);
        s->requestResults.insert(id, "pending");
        s->invalidateLookaheadLocked();
        s->commands.push_back({"remote_append", url, -1, -1, id});
        calldata_set_string(call, "requestId", qPrintable(id));
        status = "pending";
      }
    }
    calldata_set_string(call, "status", qPrintable(status));
  }
  static void importProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    auto payload = QString::fromUtf8(calldata_string(call, "urls"));
    if (payload.size() > 65536)
      return;
    auto list = QJsonDocument::fromJson(payload.toUtf8());
    if (!list.isArray() || list.array().isEmpty() || list.array().size() > 101)
      return;
    std::lock_guard<std::mutex> l(s->mutex);
    if (s->closing || s->commands.size() >= 64)
      return;
    while (s->requestOrder.size() >= 256) {
      auto it = std::find_if(s->requestOrder.begin(), s->requestOrder.end(),
                             [&](const QString &k) {
                               return s->requestResults.value(k) != "pending";
                             });
      if (it == s->requestOrder.end())
        return;
      s->requestResults.remove(*it);
      s->requestOrder.erase(it);
    }
    auto id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    s->requestOrder.append(id);
    s->requestResults.insert(id, "pending");
    s->invalidateLookaheadLocked();
    s->commands.push_back(
        {calldata_bool(call, "play") ? "import_play" : "import_append", payload,
         -1, -1, id});
    calldata_set_string(call, "requestId", qPrintable(id));
  }
  static void requestStatusProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    auto id = QString::fromUtf8(calldata_string(call, "requestId"));
    std::lock_guard<std::mutex> l(s->mutex);
    auto status = s->requestResults.value(id, "unknown_request");
    calldata_set_string(call, "status", qPrintable(status));
  }
  static void statusProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    std::lock_guard<std::mutex> l(s->mutex);
    calldata_set_string(call, "title", qPrintable(s->title));
    calldata_set_string(call, "error", qPrintable(s->error));
    calldata_set_int(call, "width", s->videoWidth.load());
    calldata_set_int(call, "height", s->videoHeight.load());
  }
  static void audioHealthProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    const auto health = s->audioHandoff ? s->audioHandoff->health()
                                        : AudioHandoff::Health{};
    calldata_set_int(call, "queuedUs", health.queuedUs);
    calldata_set_int(call, "overflowDrops", health.overflowDrops);
  }
  static void chromaStatusProc(void *data, calldata_t *call) {
    auto *s=static_cast<Source *>(data);
    calldata_set_bool(call,"requested",s->chromaRequested.load());
    calldata_set_bool(call,"available",!s->audioOnly&&obs_source_get_display_name("streaming_media_chroma_decoder"));
    calldata_set_bool(call,"selected",s->chromaSelected);
    long long frames=0;
    if(s->chromaSelected&&s->child){
      calldata_t hint;calldata_init(&hint);
      if(proc_handler_call(obs_source_get_proc_handler(s->child),"sm_chroma_decoder_v1",&hint))
        frames=calldata_int(&hint,"frames");
      calldata_free(&hint);
    }
    calldata_set_int(call,"frames",frames);
  }
  static void seekActivityProc(void *data, calldata_t *call) {
    auto *s=static_cast<Source *>(data);
    const auto gen=s->epoch.load();
    bool pending=false;
    {
      std::lock_guard<std::mutex> lock(s->mutex);
      pending=s->pendingSegmentSeek&&s->pendingSegmentSeek->first==gen;
    }
    const bool active=!s->audioOnly&&
      ((s->accept&&(pending||s->seekActivity.active(nowMs(),gen)))||
       (s->segmentSeeking&&s->resumeGate));
    calldata_set_bool(call,"active",active&&gen==s->epoch.load());
  }
  static void playbackHealthProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    auto gen = s->epoch.load();
    auto seekSerial = s->healthSeekSerial.load();
    auto snapshot = s->playbackHealth.read(nowMs(), gen, seekSerial);
    if (gen != s->epoch.load() || seekSerial != s->healthSeekSerial.load())
      snapshot = {};
    calldata_set_string(call, "phase", playbackPhaseName(snapshot.phase));
    calldata_set_int(call, "sampleAgeMs", snapshot.ageMs);
    calldata_set_int(call, "progressAgeMs", snapshot.progressAgeMs);
    calldata_set_int(call, "recoveryAttempts", snapshot.attempts);
  }
  static void snapshotProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    static std::atomic<int64_t> nextRevision{0};
    DockStatic fields;
    int64_t revision;
    uint64_t gen, serial;
    {
      std::lock_guard<std::mutex> lock(s->mutex);
      gen = s->epoch.load();
      serial = s->healthSeekSerial.load();
      fields = {s->dockUrl, s->dockQueue, s->title, s->error, s->mediaInfo,
                s->dockAutoplay, s->dockRepeat, s->videoWidth.load(),
                s->videoHeight.load()};
      if (!s->dockRevision || !(fields == s->lastDockStatic)) {
        s->lastDockStatic = fields;
        s->dockRevision = ++nextRevision;
      }
      revision = s->dockRevision;
    }
    auto health = s->playbackHealth.read(nowMs(), gen, serial);
    const auto audio = s->audioHandoff ? s->audioHandoff->health()
                                      : AudioHandoff::Health{};
    if (gen != s->epoch.load() || serial != s->healthSeekSerial.load()) {
      // A concurrent transport transition invalidated the sample. The
      // reader may use legacy polling for this tick, never cache this data.
      calldata_set_int(call, "rev", 0);
      return;
    }
    const bool full = calldata_int(call, "seenRev") != revision;
    calldata_set_int(call, "rev", revision);
    calldata_set_bool(call, "full", full);
    if (full) {
      calldata_set_string(call, "url", qPrintable(fields.url));
      calldata_set_string(call, "queue", qPrintable(fields.queue));
      calldata_set_string(call, "title", qPrintable(fields.title));
      calldata_set_string(call, "error", qPrintable(fields.error));
      calldata_set_string(call, "info", qPrintable(fields.info));
      calldata_set_bool(call, "autoAdvance", fields.autoplay);
      calldata_set_int(call, "repeatMode", fields.repeat);
      calldata_set_int(call, "width", fields.width);
      calldata_set_int(call, "height", fields.height);
    }
    calldata_set_string(call, "phase", playbackPhaseName(health.phase));
    calldata_set_int(call, "sampleAgeMs", health.ageMs);
    calldata_set_int(call, "progressAgeMs", health.progressAgeMs);
    calldata_set_int(call, "recoveryAttempts", health.attempts);
    calldata_set_int(call, "episodes", health.bufferingEpisodes);
    calldata_set_int(call, "observedMs", health.bufferingObservedMs);
    calldata_set_int(call, "currentMs", health.currentBufferingMs);
    calldata_set_int(call, "queuedUs", audio.queuedUs);
    calldata_set_int(call, "overflowDrops", audio.overflowDrops);
  }
  static void bufferingHealthProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    const auto gen = s->epoch.load(), serial = s->healthSeekSerial.load();
    auto snapshot = s->playbackHealth.read(nowMs(), gen, serial);
    if (gen != s->epoch.load() || serial != s->healthSeekSerial.load())
      snapshot = {};
    calldata_set_int(call, "episodes", snapshot.bufferingEpisodes);
    calldata_set_int(call, "observedMs", snapshot.bufferingObservedMs);
    calldata_set_int(call, "currentMs", snapshot.currentBufferingMs);
    calldata_set_int(call, "sampleAgeMs", snapshot.ageMs);
  }
  void destroyPreviewGraphics() {
    if (previewStage)
      gs_stagesurface_destroy(previewStage);
    if (previewRender)
      gs_texrender_destroy(previewRender);
    previewStage = nullptr;
    previewRender = nullptr;
    capturePhase = 0;
    captureGeneration = 0;
  }
  void capturePreview() {
    const auto gen = epoch.load();
    const auto now = nowMs();
    if (capturePhase && (captureGeneration != gen || !accept || resumeGate ||
                         previewRequest.load() != gen ||
                         now - previewRequestTime.load() > 2000)) {
      obs_enter_graphics();
      destroyPreviewGraphics();
      obs_leave_graphics();
    }
    if (!accept || resumeGate || closing || !gen ||
        previewRequest.load() != gen ||
        now - previewRequestTime.load() > 2000 || now < previewRetryAt)
      return;
    {
      std::lock_guard<std::mutex> lock(previewMutex);
      if (previewGeneration == gen)
        return;
    }
    obs_enter_graphics();
    if (capturePhase == 0) {
      auto w = videoWidth.load(), h = videoHeight.load();
      captureSize = previewSize(w, h);
      if (validPreviewSize(captureSize)) {
        previewRender = gs_texrender_create(GS_RGBA, GS_ZS_NONE);
        previewStage = gs_stagesurface_create(captureSize.width(),
                                              captureSize.height(), GS_RGBA);
        if (previewRender && previewStage &&
            gs_texrender_begin(previewRender, captureSize.width(),
                               captureSize.height())) {
          vec4 zero;
          vec4_zero(&zero);
          gs_clear(GS_CLEAR_COLOR, &zero, 0.0f, 0);
          gs_ortho(0, float(w), 0, float(h), -100, 100);
          gs_blend_state_push();
          gs_blend_function(GS_BLEND_ONE, GS_BLEND_ZERO);
          obs_source_video_render(child);
          gs_blend_state_pop();
          gs_texrender_end(previewRender);
          captureGeneration = gen;
          capturePhase = 1;
        } else {
          destroyPreviewGraphics();
          previewRetryAt = now + 1000;
        }
      }
    } else if (capturePhase == 1) {
      gs_stage_texture(previewStage, gs_texrender_get_texture(previewRender));
      capturePhase = 2;
    } else {
      uint8_t *pixels = nullptr;
      uint32_t stride = 0;
      QImage image;
      if (gs_stagesurface_map(previewStage, &pixels, &stride)) {
        image = copyPreviewFrame(pixels, stride, captureSize);
        gs_stagesurface_unmap(previewStage);
      }
      destroyPreviewGraphics();
      previewRetryAt = now + 1000;
      if (visiblePreviewFrame(image) && epoch == gen && accept && !resumeGate) {
        std::lock_guard<std::mutex> lock(previewMutex);
        capturedPreview = std::move(image);
        previewGeneration = gen;
      }
    }
    obs_leave_graphics();
  }
  static void previewProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    auto gen = s->epoch.load();
    calldata_set_int(call, "generation", gen);
    if (!s->accept || s->resumeGate || !s->videoWidth || !s->videoHeight)
      return;
    s->previewRequestTime = nowMs();
    s->previewRequest = gen;
    QImage image;
    {
      std::lock_guard<std::mutex> lock(s->previewMutex);
      if (s->previewGeneration != gen ||
          calldata_int(call, "seen") == int64_t(gen))
        return;
      image = s->capturedPreview;
    }
    if (s->epoch != gen || !s->accept || s->resumeGate || image.isNull())
      return;
    QByteArray raw(reinterpret_cast<const char *>(image.constBits()),
                   image.sizeInBytes());
    auto encoded = raw.toBase64();
    calldata_set_int(call, "width", image.width());
    calldata_set_int(call, "height", image.height());
    calldata_set_string(call, "pixels", encoded.constData());
  }
  static void infoProc(void *data, calldata_t *call) {
    auto s = static_cast<Source *>(data);
    std::lock_guard<std::mutex> lock(s->mutex);
    calldata_set_string(call, "json", qPrintable(s->mediaInfo));
  }
  void publishInactiveHealth() {
    using P = PlaybackPhase;
    const auto gen = epoch.load();
    const auto serial = healthSeekSerial.load();
    const auto phase = loading ? (recovery.attempts() ? P::Recovering : P::Opening)
                       : failed ? P::Error : finished ? P::Ended : P::Idle;
    playbackHealth.observe(nowMs(), gen, serial, phase, 0, recovery.attempts());
  }
  void setPaused(bool paused) {
    auto s = this;
    s->desiredPaused = paused;
    if (paused) s->invalidateLookahead();
    if (paused && s->resumeGate && !s->segmentSeeking)
      s->startupHold = true;
    {
      std::lock_guard<std::mutex> lock(s->mutex);
      if (s->bookmarkEpoch && s->bookmark.mode != ResumeMode::Stopped)
        s->bookmark.mode = paused ? ResumeMode::Paused : ResumeMode::Playing;
    }
    if (s->segmentVod || s->segmentSeeking)
      s->segmentPaused = paused;
    if (s->segmentSeeking && (!s->accept || s->resumeGate))
      return;
    if (s->accept && !s->resumeGate)
      obs_source_media_play_pause(s->child, paused);
    else if (!paused && !s->loading && !s->resumeGate)
      s->reload();
  }
  void processQueue() {
    std::deque<QueueCommand> local;
    std::optional<SkipTicket> skip;
    {
      std::lock_guard<std::mutex> l(mutex);
      local.swap(commands);
      skip = std::move(skipFailure);
      skipFailure.reset();
    }
    bool ended = false;
    uint64_t endedGeneration = 0;
    if (!accept)
      publishInactiveHealth();
    if (accept) {
      videoWidth = audioOnly ? 0 : obs_source_get_base_width(child);
      videoHeight = audioOnly ? 0 : obs_source_get_base_height(child);
      const bool mediaReady =
          audioOnly ? audioSeen.load() == epoch.load() : videoWidth.load() > 0;
      const auto gen = epoch.load();
      const auto serial = healthSeekSerial.load();
      auto st = obs_source_media_get_state(child);
      auto pos = obs_source_media_get_time(child),
           dur = obs_source_media_get_duration(child);
      dur = kickClipDuration(dur, kickClipReportedDuration.load());
      bool endSignal = decoderEnded.exchange(false);
      if (finiteHlsClock) {
        if (!endSignal && st == OBS_MEDIA_STATE_PLAYING && mediaReady &&
            vodClock.observe(pos))
          blog(LOG_DEBUG, "[streaming-media] Finite HLS timestamp origin: %lld",
               (long long)pos);
        pos = vodClock.position(pos);
        if (segmentVod) {
          if (vodClock.ready())
            pos += segmentStart.load();
          dur = segmentDuration.load();
          if (vodClock.ready() && st == OBS_MEDIA_STATE_PLAYING && mediaReady &&
              resumeGate && !endSignal) {
            if (startupHold && desiredPaused) {
              if (!holdIssued) {
                obs_source_media_play_pause(child, true);
                holdIssued = true;
              }
            } else {
              resumeGate = false;
              startupHold = false;
              restoringStartup = false;
              resumeTarget = 0;
              resumeIssued = false;
              segmentSeeking = false;
              cachedSeekOpening = false;
              blog(LOG_DEBUG, "[streaming-media] VOD segment start %lld",
                   (long long)segmentStart.load());
              if (segmentPaused)
                obs_source_media_play_pause(child, true);
            }
          }
        }
      }
      if (!segmentVod && resumeGate && !endSignal &&
          st == OBS_MEDIA_STATE_PLAYING && pos > 0 && dur > 0 && mediaReady) {
        if (!resumeIssued) {
          resumeTarget = std::clamp<int64_t>(resumeTarget, 0,
                                             std::max<int64_t>(0, dur - 1000));
          progress.seek(resumeTarget);
          obs_source_media_set_time(child, finiteHlsClock
                                               ? vodClock.target(resumeTarget)
                                               : resumeTarget);
          resumeIssued = true;
          seekIssuedAt = nowMs();
          resumeDeadline = nowMs() + 18000;
        } else if (std::abs(pos - resumeTarget) <= 2000 &&
                   (!(startupHold || restoringStartup) ||
                    nowMs() - seekIssuedAt >= 750)) {
          if (startupHold && desiredPaused) {
            if (!holdIssued) {
              obs_source_media_play_pause(child, true);
              holdIssued = true;
            }
          } else {
            resumeGate = false;
            startupHold = false;
            restoringStartup = false;
            resumeTarget = 0;
            resumeIssued = false;
            blog(LOG_INFO, "[streaming-media] Recovered VOD playback position");
          }
        }
      }
      if (startupHold && holdIssued && !endSignal) {
        // FFmpeg announces PAUSED before its asynchronous decoder seek and
        // pause actually settle. Keep the output gate closed until its clock
        // has remained stable, rather than exposing a transient timestamp.
        if (st == OBS_MEDIA_STATE_PAUSED) {
          if (holdPosition < 0 || std::abs(pos - holdPosition) > 100) {
            holdPosition = pos;
            holdStableSince = nowMs();
          }
        } else {
          holdPosition = -1;
          holdStableSince = 0;
        }
        if (!desiredPaused ||
            (holdStableSince && nowMs() - holdStableSince >= 650)) {
          if (!desiredPaused)
            obs_source_media_play_pause(child, false);
          startupHold = false;
          restoringStartup = false;
          holdIssued = false;
          resumeGate = false;
          resumeTarget = 0;
          resumeIssued = false;
          segmentSeeking = false;
        }
      }
      if (!resumeGate && mediaReady && !endSignal &&
          (st == OBS_MEDIA_STATE_PLAYING || st == OBS_MEDIA_STATE_PAUSED))
        observeBookmark(gen, pos, sessionLive);
      using P = PlaybackPhase;
      const auto phase = endSignal || st == OBS_MEDIA_STATE_ENDED ? P::Ended
          : st == OBS_MEDIA_STATE_ERROR ? P::Error
          : desiredPaused || st == OBS_MEDIA_STATE_PAUSED ? P::Paused
          : resumeGate || st == OBS_MEDIA_STATE_OPENING ? P::Opening
          : st == OBS_MEDIA_STATE_BUFFERING ? P::Buffering
          : st == OBS_MEDIA_STATE_PLAYING
              ? (!mediaReady ? P::Starting : sessionLive ? P::LiveUnverified
                                                         : pos > 0 ? P::Playing : P::Starting)
              : P::Unknown;
      bool resumeTimeout =
          resumeGate && resumeDeadline > 0 && nowMs() >= resumeDeadline;
      const auto prefetchedDeadline = prefetchedOpeningDeadline.load();
      const bool prefetchedTimeout = prefetchedDeadline && !played &&
          !desiredPaused && nowMs() >= prefetchedDeadline;
      bool unexpectedStop = played && st == OBS_MEDIA_STATE_STOPPED;

      if (dur > 0)
        lastDuration = dur;
      if (pos > 0 && !endSignal && st != OBS_MEDIA_STATE_ENDED &&
          st != OBS_MEDIA_STATE_ERROR)
        progress.observe(pos);
      if (st == OBS_MEDIA_STATE_PLAYING && !resumeGate && !played && pos > 0 &&
          mediaReady) {
        played = true;
        prefetchedOpeningDeadline = 0;
        {
          std::lock_guard<std::mutex> lock(mutex);
          consecutiveSkips = 0;
        }
        obs_source_media_started(parent);
      }
      if (resumeTimeout || prefetchedTimeout || unexpectedStop || endSignal ||
          ((st == OBS_MEDIA_STATE_ENDED || st == OBS_MEDIA_STATE_ERROR) &&
           lastChildState != st)) {
        ended = (endSignal || st == OBS_MEDIA_STATE_ENDED) && played &&
                reachedVodEnd(progress.position(), lastDuration, sessionLive);
        blog(LOG_DEBUG,
             "[streaming-media] Decoder ended: position=%lld duration=%lld "
             "natural=%d",
             (long long)progress.position(), (long long)lastDuration, ended);
        accept = false;
        if (audioHandoff)
          audioHandoff->reset(epoch.load());
        clearChild();
        if (ended) {
          endedGeneration = gen;
          finalDuration = lastDuration;
          finished = true;
          markStopped();
          obs_source_media_ended(parent);
        } else {
          auto position = resumeGate ? resumeTarget : progress.position();
          if (prefetchedOpeningDeadline.exchange(0) && !played && local.empty()) {
            Request req;
            bool manualPending;
            {
              std::lock_guard<std::mutex> lock(mutex);
              req=current;
              manualPending=!commands.empty() || pendingSegmentSeek.has_value();
            }
            if (!manualPending && gen==epoch.load() && !desiredPaused) {
              blog(LOG_DEBUG,"[streaming-media] Lookahead opening failed; resolving fresh item");
              queue(req);
              return;
            }
          }
          // A cached seek is an explicit user operation. Give its opening
          // failure one fresh resolve, without consuming general recovery.
          // Pending manual queue commands take precedence.
          if (cachedSeekOpening.exchange(false) && local.empty()) {
            Request req;
            bool manualPending;
            {
              std::lock_guard<std::mutex> lock(mutex);
              req = current;
              manualPending = !commands.empty() || pendingSegmentSeek.has_value();
            }
            if (!manualPending && gen == epoch.load()) {
              req.resumeMs = position;
              queue(req, false, true, false);
              return;
            }
          }
          if (!(played || recovery.attempts() > 0) ||
              !scheduleRecovery(position, sessionLive)) {
            resumeGate = false;
            fail("Playback interrupted; use Retry to resolve fresh media");
          }
        }
      }
      if (!accept)
        publishInactiveHealth();
      else {
        const auto sampled = nowMs();
        playbackHealth.observe(sampled, gen, serial, phase, pos,
                               recovery.attempts(), !sessionLive);
        const auto health = playbackHealth.read(sampled, epoch.load(),
                                                healthSeekSerial.load());
        bool recoverEnabled, clockEnabled, pendingAction;
        {
          std::lock_guard<std::mutex> lock(mutex);
          recoverEnabled = current.recover;
          clockEnabled = current.recoverClockStalls;
          pendingAction = pendingSegmentSeek.has_value() || !commands.empty();
        }
        if (accept && gen == epoch.load() && serial == healthSeekSerial.load() &&
            shouldRecoverClockStall(health.phase, recoverEnabled, clockEnabled,
                sessionLive, desiredPaused.load(),
                pendingAction || !local.empty() || resumeGate.load()) &&
            scheduleRecovery(progress.position(), false)) {
          blog(LOG_INFO, "[streaming-media] VOD clock recovery: %s",
               playbackPhaseName(health.phase));
          publishInactiveHealth();
        }
      }
      lastChildState = st;
    }
    if (local.empty() && !ended && !skip)
      return;
    auto settings = obs_source_get_settings(parent);
    auto q = MediaQueue::fromJson(
        QString::fromUtf8(obs_data_get_string(settings, "queue")));
    auto original = q.serialize();
    QString url = QString::fromUtf8(obs_data_get_string(settings, "url"));
    bool autoAdvance = obs_data_get_bool(settings, "auto_advance");
    auto mode = repeatMode(obs_data_get_int(settings, "repeat_mode"));
    const auto initialMode = mode;
    bool remoteEnabled = obs_data_get_bool(settings, "remote_requests");
    const bool moderatorEnabled = remoteEnabled && obs_data_get_bool(settings,"remote_controls");
    const bool skipEnabled = obs_data_get_bool(settings, "skip_unavailable");
    obs_data_release(settings);
    const auto initialUrl = url.trimmed();
    bool initialAuto = autoAdvance, load = false;
    QList<QPair<QString, QString>> receipts;
    bool transportIntent = false;
    // Commands are serialized on the OBS video thread; stale indexed actions
    // cannot silently target another entry after a queue change.
    for (const auto &c : local) {
      auto matches = [&] {
        return c.row >= 0 && c.row < q.items().size() &&
               q.items()[c.row] == c.url;
      };
      if (c.moderation) {
        QString outcome="applied";
        if (!moderatorEnabled) outcome="disabled";
        else if (!c.expectedQueue.isEmpty() && c.expectedQueue!=q.serialize()) outcome="stale";
        else if(c.op=="remove") {
          if(q.take(c.row).isEmpty())outcome="invalid";
        } else if(c.op=="move") {
          if(!q.move(c.row,c.target))outcome="invalid";
        } else if(c.op=="clear") q=MediaQueue{};
        else if(c.op=="auto_advance_on"||c.op=="auto_advance_off")
          autoAdvance=c.op=="auto_advance_on";
        else if(c.op=="next") {
          auto chosen=q.take(0);
          if(chosen.isEmpty())outcome="invalid";
          else {url=chosen;load=true;transportIntent=true;}
        } else if(c.op=="stop") {
          // An earlier selection in this batch can still be committed, but
          // do not claim a stop succeeded while its deferred load is pending.
          if(load)outcome="busy";
          else {transportIntent=true;cancel();markStopped();}
        } else if(c.op=="play"||c.op=="pause"||c.op=="restart") {
          if(load)outcome="busy";
          else if(url.isEmpty())outcome="invalid";
          else {
            transportIntent=true;
            if(c.op=="restart") reload();
            else setPaused(c.op=="pause");
          }
        } else outcome="invalid";
        receipts.append({c.requestId,outcome});
        continue;
      }
#ifdef STREAMING_MEDIA_CORE_ONLY
      if(!c.expectedQueue.isEmpty()){
        QString outcome="applied";
        if(QJsonDocument::fromJson(c.expectedQueue.toUtf8()).object()!=queueSnapshot(q,url,autoAdvance))
          outcome="stale";
        else if(c.op=="append"){
          auto candidate=q;
          if(!candidate.append(canonicalMediaUrl(c.url))||candidate.serialize().size()>100000)outcome="invalid";
          else q=std::move(candidate);
        }else if(c.op=="remove"){
          if(q.take(c.row).isEmpty())outcome="invalid";
        }else if(c.op=="move"){
          if(!q.move(c.row,c.target))outcome="invalid";
        }else if(c.op=="clear")q=MediaQueue{};
        else if(c.op=="autoplay")autoAdvance=c.target!=0;
        else if(c.op=="shuffle")q.shuffle();
        else if(c.op=="load"){url=canonicalMediaUrl(c.url);load=true;}
        else if(c.op=="play"||c.op=="next"){
          auto chosen=q.take(c.op=="next"?0:c.row);
          if(chosen.isEmpty())outcome="invalid";
          else{url=chosen;load=true;}
        }else outcome="invalid";
        receipts.append({c.requestId,outcome});
        continue;
      }
#endif
      if (c.op == "remote_append")
        receipts.append(
            {c.requestId, validSourceMediaUrl(c.url, audioOnly)
                              ? q.appendRequest(c.url, url, remoteEnabled)
                              : "invalid_url"});
      else if (c.op == "import_append" || c.op == "import_play") {
        auto list = QJsonDocument::fromJson(c.url.toUtf8()).array();
        QStringList urls;
        for (auto entry : list)
          if (entry.isString() && urls.size() < 101 &&
              validSourceMediaUrl(entry.toString(), audioOnly))
            urls.append(entry.toString());
        auto imported =
            applyPlaylistImport(q, urls, c.op == "import_play", audioOnly);
        if (!imported.playUrl.isEmpty()) {
          url = imported.playUrl;
          load = true;
          autoAdvance = true;
        }
        receipts.append(
            {c.requestId, QString("imported:%1:%2")
                              .arg(imported.added)
                              .arg(!imported.playUrl.isEmpty() ? 1 : 0)});
      } else if (c.op == "append" && validSourceMediaUrl(c.url, audioOnly))
        q.append(c.url);
      else if (c.op == "remove" && matches())
        q.take(c.row);
      else if (c.op == "move" && matches())
        q.move(c.row, c.target);
      else if (c.op == "clear")
        q = MediaQueue{};
      else if (c.op == "autoplay")
        autoAdvance = c.target != 0;
      else if (c.op == "repeat" && c.target >= 0 && c.target <= 2)
        mode = repeatMode(c.target);
      else if (c.op == "shuffle")
        q.shuffle();
      else if (c.op == "load" && validSourceMediaUrl(c.url.trimmed(), audioOnly)) {
        const auto requested = c.url.trimmed();
        auto twitch = canonicalProviderUrl(requested);
        url = twitch.isEmpty() ? requested : twitch;
        load = true;
      } else if (c.op == "play" && matches()) {
        url = q.take(c.row);
        load = true;
      } else if (c.op == "next" && !q.items().isEmpty()) {
        url = q.take(0);
        load = true;
      }
    }
    bool naturalLoad = false;
    if (ended && !load && !transportIntent && finished && !desiredPaused) {
      std::lock_guard<std::mutex> lock(mutex);
      if (endedGeneration == epoch.load() && commands.empty() &&
          !pendingSegmentSeek && current.url == url.trimmed() &&
          finished && !desiredPaused) {
        auto candidate = q;
        auto chosen = candidate.naturalNext(url, mode, autoAdvance);
        if (validSourceMediaUrl(chosen, audioOnly)) {
          q = std::move(candidate);
          url = chosen;
          load = naturalLoad = true;
          if (url.trimmed() != initialUrl)
            endContinuation = SkipTicket{endedGeneration, url.trimmed()};
        }
      }
    }
    if (skip && skipEnabled && autoAdvance && !load && local.empty() &&
        !ended && failed && !desiredPaused && !q.items().isEmpty() &&
        !recovery.waiting()) {
      std::lock_guard<std::mutex> lock(mutex);
      const auto next = q.items().first();
      if (commands.empty() && !pendingSegmentSeek &&
          skip->generation == epoch.load() && skip->url == url.trimmed() &&
          skip->url == current.url && failed && !desiredPaused &&
          validSourceMediaUrl(next, audioOnly) &&
          canonicalMediaUrl(next) != canonicalMediaUrl(url)) {
        if (consecutiveSkips < maxConsecutiveSkips) {
          ++consecutiveSkips;
          url = q.take(0);
          skipContinuation = SkipTicket{skip->generation, url.trimmed()};
          load = true;
          blog(LOG_INFO, "[streaming-media] Skipped unavailable item (%d/%d)",
               consecutiveSkips, maxConsecutiveSkips);
        } else {
          error += " · Automatic skip limit reached; choose the next item manually";
        }
      }
    }
    if (original != q.serialize() || initialAuto != autoAdvance || initialMode != mode || load) {
      auto patch = obs_data_create();
      obs_data_set_string(patch, "queue", qPrintable(q.serialize()));
      obs_data_set_bool(patch, "auto_advance", autoAdvance);
      obs_data_set_int(patch, "repeat_mode", static_cast<int>(mode));
      if (load) {
        // A manual selection wins over a scheduled retry.
        if (recovery.waiting())
          cancel();
        obs_data_set_string(patch, "url", qPrintable(url));
      }
      obs_source_update(parent, patch);
      obs_data_release(patch);
      if (load && url.trimmed() == initialUrl &&
          (!naturalLoad || (finished && !desiredPaused && endedGeneration == epoch.load())))
        reload();
    }
#ifdef STREAMING_MEDIA_CORE_ONLY
    if(original!=q.serialize()||initialAuto!=autoAdvance||load||!receipts.isEmpty()){
      std::lock_guard<std::mutex> l(mutex);
      publishQueueLocked(queueSnapshot(q,url,autoAdvance));
      for(const auto& receipt:receipts)requestResults.insert(receipt.first,receipt.second);
    }
#else
    if (!receipts.isEmpty()) {
      std::lock_guard<std::mutex> l(mutex);
      for (const auto &receipt : receipts)
        requestResults.insert(receipt.first, receipt.second);
    }
#endif
  }
  void considerLookahead() {
    const auto now = nowMs();
    if (now < nextLookaheadCheck) return;
    nextLookaheadCheck = now + 250;
    if (!accept || loading || resumeGate || !played || sessionLive ||
        desiredPaused || lastChildState != OBS_MEDIA_STATE_PLAYING ||
        lastDuration <= 30000 || progress.position() < lastDuration - 20000)
      return;
    const auto admissionToken=lookaheadToken.load();
    auto *settings = obs_source_get_settings(parent);
    const auto q = MediaQueue::fromJson(QString::fromUtf8(obs_data_get_string(settings,"queue")));
    const bool eligible = lookaheadEligible(obs_data_get_bool(settings,"prefetch_next"),
        obs_data_get_bool(settings,"auto_advance"),repeatMode(obs_data_get_int(settings,"repeat_mode")),
        sessionLive,true,lastDuration,progress.position(),
        QString::fromUtf8(obs_data_get_string(settings,"url")),q.items().value(0),audioOnly);
    obs_data_release(settings);
    if (!eligible) return;
    Request req;
    const auto gen=epoch.load();
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (lookaheadAttempt || pending || !commands.empty() || pendingSegmentSeek ||
          !accept || desiredPaused || epoch!=gen || lookaheadToken!=admissionToken) return;
      req=current;
    }
    req.url=q.items().first();
    req.resumeMs=0;req.startupRestore=false;req.startupPaused=false;
    req.indexedManifest.reset();req.id=gen;
    auto key=lookaheadKey(req,gen);
    if (!key) return;
    {
      std::lock_guard<std::mutex> lock(mutex);
      if (lookaheadAttempt || pending || !commands.empty() || pendingSegmentSeek ||
          !accept || desiredPaused || epoch!=gen || lookaheadToken!=admissionToken) return;
      req.lookaheadToken=++lookaheadToken;
      lookaheadAttempt=*key;
      lookaheadPending=LookaheadJob{req,*key};
    }
    blog(LOG_DEBUG, "[streaming-media] Lookahead started");
    cv.notify_one();
  }
  void applyDeferredAudioCallbacks() {
    if (!audioOnly)
      return;
    obs_data_t *settings = nullptr;
    bool restore = false;
    {
      std::lock_guard<std::mutex> lock(mutex);
      settings = std::exchange(deferredUpdate, nullptr);
      restore = std::exchange(deferredBookmarkRestore, false);
    }
    if (settings) {
      update(settings, false, true);
      obs_data_release(settings);
    }
    if (restore) {
      auto *currentSettings = obs_source_get_settings(parent);
      restorePrivateBookmark(currentSettings, true);
      obs_data_release(currentSettings);
    }
  }
  void tick() {
    applyDeferredAudioCallbacks();
    // OBS applies video-source updates on a later video tick. Do not admit
    // old decoder frames/audio or signals while that update is pending.
    const bool updated = decoderUpdated.exchange(false);
    if (updated) {
      retiredCaches.clear();
      retiredPlaylists.clear();
    }
    if (waitingDecoder && updated) {
      waitingDecoder = false;
      decoderEnded = false;
      accept = true;
      if (resumeGate)
        resumeDeadline = nowMs() + 25000;
      loading = false;
    }
    processQueue();
    considerLookahead();
    if (!audioOnly)
      capturePreview();
    std::optional<std::pair<uint64_t, int64_t>> seekRequest;
    Request seekReq;
    {
      std::lock_guard<std::mutex> lock(mutex);
      seekRequest = pendingSegmentSeek;
      pendingSegmentSeek.reset();
      seekReq = current;
    }
    if (seekRequest && seekRequest->first == epoch && segmentVod && accept) {
      seekReq.resumeMs = seekRequest->second;
      queue(seekReq, false, true);
    }
    if (auto attempt = recovery.take(nowMs())) {
      Request req;
      {
        std::lock_guard<std::mutex> l(mutex);
        req = current;
      }
      if (req.recover) {
        req.resumeMs = attempt->position;
        req.startupRestore = retryStartupRestore;
        queue(req, true);
        std::lock_guard<std::mutex> l(mutex);
        error = QString("Reconnecting · attempt %1 of 2").arg(attempt->attempt);
      } else
        cancel();
    }
    std::optional<Result> r;
    {
      std::lock_guard<std::mutex> l(mutex);
      if (result) {
        r = std::move(result);
        result.reset();
      }
    }
    if (!r || epoch != r->req.id)
      return;
    if (!r->media.error.isEmpty() || !child) {
      const bool retryable = r->media.retryResolution.value_or(recovery.attempts() > 0);
      if (!child || !retryable || !scheduleRecovery(r->req.resumeMs, false)) {
        resumeGate = false;
        fail(child ? r->media.error : QString("Native media decoder unavailable"));
        if (child && r->media.failureKind == MediaFailureKind::UnavailableItem) {
          std::lock_guard<std::mutex> lock(mutex);
          if (epoch == r->req.id && current.url == r->req.url)
            skipFailure = SkipTicket{r->req.id, r->req.url};
        }
      }
      blog(LOG_WARNING, "[streaming-media] %s", qPrintable(r->media.error));
      return;
    }
    if (r->prefetched) {
      auto key=lookaheadKey(r->req,r->req.id);
      if (!key || key->route!=r->prefetchRoute || key->engine!=r->prefetchEngine) {
        queue(r->req);
        return;
      }
    }
    if (r->media.cachedSeek) {
      const auto route = indexedSeekRoute(QProcessEnvironment::systemEnvironment());
      if (!route || !r->media.indexedManifest || *route != r->media.indexedManifest->route ||
          nowMs() - r->media.indexedManifest->validatedAt >= 60000) {
        queue(r->req, false, true, false);
        return;
      }
    }
    if (!r->media.playbackProxy.isEmpty()) {
      const auto base = QProcessEnvironment::systemEnvironment();
      const auto currentProxy = playbackProxy(base);
      const bool loopback = bool(r->media.playlistLease);
      if (!currentProxy || *currentProxy != r->media.playbackProxy ||
          (loopback && !loopbackHlsEnabled(base)) ||
          (!loopback && (r->media.hlsDirect || !r->media.manifest.isEmpty() ||
                         r->media.directDemuxer.isEmpty()))) {
        fail("HTTP proxy requires a validated rendition and unchanged proxy settings");
        return;
      }
    }
    QString input = r->media.direct;
    if (r->media.playlistLease) {
      input = r->media.playlistLease->url;
    } else if (!r->media.manifest.isEmpty()) {
      input = temp.filePath(QString::number(r->req.id) + ".m3u8");
      QFile f(input);
      if (!temp.isValid() ||
          !f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
        fail("Cannot create private manifest");
        blog(LOG_WARNING, "[streaming-media] Cannot create private manifest");
        return;
      }
      f.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner);
      auto manifest = r->media.manifest;
      if (!r->media.videoPlaylist.isEmpty() &&
          !r->media.audioPlaylist.isEmpty()) {
        auto writePlaylist = [&](const QString &suffix,
                                 const QByteArray &bytes) {
          auto path =
              temp.filePath(QString::number(r->req.id) + suffix + ".m3u8");
          QFile playlist(path);
          if (!playlist.open(QIODevice::WriteOnly | QIODevice::NewOnly))
            return QString{};
          playlist.setPermissions(QFileDevice::ReadOwner |
                                  QFileDevice::WriteOwner);
          if (playlist.write(bytes) != bytes.size())
            return QString{};
          return path;
        };
        auto v = writePlaylist("-video", r->media.videoPlaylist),
             a = writePlaylist("-audio", r->media.audioPlaylist);
        if (v.isEmpty() || a.isEmpty()) {
          fail("Cannot write rendition playlists");
          return;
        }
        manifest.replace(r->media.videoUrl, QFileInfo(v).fileName());
        manifest.replace(r->media.audioUrl, QFileInfo(a).fileName());
      }
      auto bytes = manifest.toUtf8();
      if (f.write(bytes) != bytes.size()) {
        fail("Cannot write media manifest");
        return;
      }
      f.close();
    }
    if (r->media.temporaryMedia && retiredCaches.size() >= 2) {
      fail("Previous temporary media is still closing");
      return;
    }
    auto settings = obs_data_create();
    bool cached = bool(r->media.temporaryMedia);
    obs_data_set_bool(settings, "is_local_file", cached);
    obs_data_set_string(settings, "local_file", qPrintable(r->media.localFile));
    obs_data_set_string(settings, "input", qPrintable(input));
    if (activeCache)
      retiredCaches.append(std::move(activeCache));
    activeCache = std::move(r->media.temporaryMedia);
    if (activePlaylist) {
      retiredPlaylists.append(std::move(activePlaylist));
      while (retiredPlaylists.size() > 2)
        retiredPlaylists.removeFirst();
    }
    activePlaylist = std::move(r->media.playlistLease);
    auto twitch = mediaProvider(r->req.url) != MediaProvider::YouTube;
    obs_data_set_string(settings, "input_format",
                        activePlaylist ? "hls"
                        : !r->media.playbackProxy.isEmpty()
                            ? qPrintable(r->media.directDemuxer)
                        : audioOnly ? (r->media.hlsDirect ? "hls" : "")
                        : twitch && !r->media.hlsDirect ? "mov"
                        : r->media.manifest.isEmpty() && !r->media.hlsDirect
                            ? ""
                            : "hls");
    const QString decoderOptions =
                        cached ? "protocol_whitelist=file"
                        : audioOnly
                            ? (r->media.manifest.isEmpty()
                                   ? "protocol_whitelist=https,tcp,tls"
                                   : "protocol_whitelist=file,https,tcp,tls "
                                     "allowed_extensions=mp4,m4s,m3u8")
                        : mediaProvider(r->req.url) == MediaProvider::TikTok
                            ? "protocol_whitelist=https,tcp,tls"
                        : mediaProvider(r->req.url) != MediaProvider::YouTube
                            ? (r->media.manifest.isEmpty()
                                   ? "protocol_whitelist=https,tcp,tls,crypto"
                                   : "protocol_whitelist=file,https,tcp,tls "
                                     "allowed_extensions=ts,mp4,m3u8")
                        : r->media.manifest.isEmpty()
                            ? ""
                            : "protocol_whitelist=file,http,https,tcp,tls,"
                              "crypto allowed_extensions=ALL";
    obs_data_set_string(
        settings, "ffmpeg_options",
        qPrintable(playbackOptions(decoderOptions,
                                   cached ? QString{} : r->media.playbackProxy,
                                   bool(activePlaylist))));
    obs_data_set_bool(settings, "seekable",
                      !r->media.live && !r->media.segmentVod);
    obs_data_set_bool(settings, "restart_on_activate", false);
    obs_data_set_bool(settings, "close_when_inactive", false);
    obs_data_set_bool(settings, "clear_on_media_end", true);
    obs_data_set_bool(settings, "hw_decode", !audioOnly && r->req.hw);
    obs_data_set_bool(settings, "log_changes", false);
    obs_data_set_int(settings, "buffering_mb", r->req.buffer);
    obs_data_set_int(settings, "speed_percent", r->req.speed);
    decoderUpdated = false;
    waitingDecoder = true;
    obs_source_update(child, settings);
    obs_data_release(settings);
    {
      std::lock_guard<std::mutex> l(mutex);
      title = r->media.title;
      mediaInfo = QString::fromUtf8(
          QJsonDocument(r->media.info).toJson(QJsonDocument::Compact));
      error.clear();
      activeIndexed = r->media.indexedManifest;
    }
    cachedSeekOpening = r->media.cachedSeek;
    prefetchedOpeningDeadline = r->prefetched ? nowMs()+15000 : 0;
    kickClipReportedDuration =
        providerExtractor(r->req.url) == "kick:clip"
            ? qint64(r->media.info.value("durationMs").toDouble(0))
            : 0;
    segmentVod = r->media.segmentVod;
    segmentStart = r->media.segmentStartMs;
    segmentDuration = r->media.segmentDurationMs;
    finiteHlsClock = (audioOnly && r->media.segmentVod) ||
                     providerExtractor(r->req.url) == "twitch:vod" ||
                     providerExtractor(r->req.url) == "kick:vod" ||
                     providerExtractor(r->req.url) == "kick:clip";
    sessionLive = r->media.live;
    if (sessionLive) {
      resumeGate = false;
      resumeTarget = 0;
      startupHold = false;
      desiredPaused = false;
    }
    decoderEnded = false;
    failed = false;
    blog(LOG_INFO, "[streaming-media] Media resolved (%s, %s)",
         r->media.live ? "live" : "VOD",
         cached                        ? "temporary MP4"
         : r->media.segmentVod         ? "indexed HLS"
         : r->media.manifest.isEmpty() ? "combined"
                                       : "HLS playlist");
  }
  void update(obs_data_t *d, bool initial = false, bool onVideoTick = false) {
    if (audioOnly && !initial && !onVideoTick) {
      auto *copy = obs_data_create();
      auto *stored = obs_source_get_settings(parent);
      obs_data_apply(copy, stored);
      obs_data_apply(copy, d);
      obs_data_release(stored);
      std::lock_guard<std::mutex> lock(mutex);
      if (deferredUpdate)
        obs_data_release(deferredUpdate);
      deferredUpdate = copy;
      return;
    }
    Request previous;
    {
      std::lock_guard<std::mutex> lock(mutex);
      previous = current;
    }
    const auto present = [&](const char *key) {
      return initial || obs_data_has_user_value(d, key);
    };
    chromaRequested=!audioOnly&&(present("decoder_chroma")?obs_data_get_bool(d,"decoder_chroma"):chromaRequested.load());
    Request r;
    r.url = present("url") ? QString::fromUtf8(obs_data_get_string(d, "url")).trimmed() : previous.url;
    r.height = present("height") ? int(obs_data_get_int(d, "height")) : previous.height;
    if (r.height < 144 || r.height > 2160)
      r.height = 1080;
    r.hw = present("hw") ? obs_data_get_bool(d, "hw") : previous.hw;
    r.speed = present("speed") ? int(obs_data_get_int(d, "speed")) : previous.speed;
    r.buffer = present("buffer") ? int(obs_data_get_int(d, "buffer")) : previous.buffer;
    r.restart = present("restart") ? obs_data_get_bool(d, "restart") : previous.restart;
    r.recover = present("auto_recover") ? obs_data_get_bool(d, "auto_recover") : previous.recover;
    r.recoverClockStalls = present("recover_clock_stalls") ? obs_data_get_bool(d, "recover_clock_stalls") : previous.recoverClockStalls;
    r.resumeOnStartup = present("resume_on_startup") ? obs_data_get_bool(d, "resume_on_startup") : previous.resumeOnStartup;
    std::optional<ResumeBookmark> restored;
    if (initial && r.resumeOnStartup)
      restored = decodeResume(
          QString::fromUtf8(obs_data_get_string(d, "resume_bookmark")),
          sourceIdentity(), r.url);
    if (restored) {
      skipInitialActivation = true;
      r.startupRestore = true;
      r.resumeMs = restored->position;
      r.startupPaused = restored->mode == ResumeMode::Paused;
    }
    bool changed, continueSkip = false, cancelledSkip = false, cancelledEnd = false;
    std::optional<Media> prepared;
    std::optional<LookaheadKey> preparedKey;
    std::optional<LookaheadReady> candidate;
    uint64_t endedGen = 0;
    {
      std::lock_guard<std::mutex> l(mutex);
      const bool autoAdvance = present("auto_advance") ? obs_data_get_bool(d, "auto_advance") : dockAutoplay;
      const auto selectedRepeat = present("repeat_mode") ? repeatMode(obs_data_get_int(d, "repeat_mode")) : repeatMode(dockRepeat);
      const bool prefetch = present("prefetch_next") && obs_data_get_bool(d, "prefetch_next");
      if (endContinuation && r.url == endContinuation->url) {
        endedGen = endContinuation->generation;
        cancelledEnd = endedGen != epoch.load() || !finished || desiredPaused;
        if (!cancelledEnd && prefetch && autoAdvance &&
            selectedRepeat!=RepeatMode::One)
          candidate=std::move(lookaheadReady);
        endContinuation.reset();
      } else if (r.url != current.url) {
        endContinuation.reset();
      }
      if (skipContinuation && r.url == skipContinuation->url) {
        continueSkip = skipContinuation->generation == epoch.load() && failed && !desiredPaused;
        cancelledSkip = !continueSkip;
        skipContinuation.reset();
      } else if (r.url != current.url) {
        skipContinuation.reset();
      }
      invalidateLookaheadLocked();
      changed = r.url != current.url || r.height != current.height ||
                r.hw != current.hw || r.speed != current.speed ||
                r.buffer != current.buffer;
      if (present("url"))
        dockUrl = QString::fromUtf8(obs_data_get_string(d, "url"));
      if (present("queue"))
        dockQueue = QString::fromUtf8(obs_data_get_string(d, "queue"));
      dockAutoplay = autoAdvance;
      dockRepeat = static_cast<int>(selectedRepeat);
      current = r;
      current.resumeMs = 0;
      current.startupPaused = false;
      current.startupRestore = false;
#ifdef STREAMING_MEDIA_CORE_ONLY
      // OBS applies external settings on the video update path. Publish the
      // same settings representation used by checked queue commands.
      publishQueueLocked(queueSnapshot(
          MediaQueue::fromJson(dockQueue), dockUrl, dockAutoplay));
#endif
    }
    if (restored && restored->mode == ResumeMode::Stopped) {
      markStopped();
      return;
    }
    if (changed) {
      if (!initial)
        skipInitialActivation = false;
      if (cancelledSkip || cancelledEnd) {
        markStopped();
        return;
      }
      if (candidate) {
        auto key=lookaheadKey(r,endedGen);
        if (key && lookaheadResultUsable(candidate->media,candidate->key,*key,
                                        candidate->resolvedAt,nowMs())) {
          prepared=std::move(candidate->media);
          preparedKey=std::move(candidate->key);
        }
      }
      queue(r, false, false, true, continueSkip, std::move(prepared), std::move(preparedKey));
    } else if (!r.recover && recovery.waiting())
      cancel();
  }
  void restorePrivateBookmark(obs_data_t *settings, bool onVideoTick = false) {
    if (audioOnly && !onVideoTick) {
      std::lock_guard<std::mutex> lock(mutex);
      deferredBookmarkRestore = true;
      return;
    }
    // libobs installs the serialized private_settings after create() and
    // before the load callback. Supersede any initial resolve using the
    // existing generation-cancelled startup path.
    if (!obs_data_get_bool(settings, "resume_on_startup"))
      return;
    auto *privateSettings = obs_source_get_private_settings(parent);
    if (!privateSettings)
      return;
    const auto raw = QString::fromUtf8(
        obs_data_get_string(privateSettings, "resume_bookmark"));
    obs_data_release(privateSettings);
    Request request;
    {
      std::lock_guard<std::mutex> lock(mutex);
      request = current;
    }
    const auto restored = decodeResume(raw, sourceIdentity(), request.url);
    if (!restored)
      return;
    skipInitialActivation = true;
    if (restored->mode == ResumeMode::Stopped) {
      cancel();
      desiredPaused = false;
      markStopped();
      return;
    }
    request.startupRestore = true;
    request.resumeMs = restored->position;
    request.startupPaused = restored->mode == ResumeMode::Paused;
    queue(request);
  }
  void reload() {
    skipInitialActivation = false;
    Request r;
    {
      std::lock_guard<std::mutex> l(mutex);
      r = current;
      skipContinuation.reset();
      endContinuation.reset();
    }
    queue(r);
  }
};
const char *name(void *) { return "Streaming Media"; }
const char *audioName(void *) { return "Streaming Audio"; }
void defaults(obs_data_t *s) {
  obs_data_set_default_int(s, "height", 1080);
  obs_data_set_default_bool(s, "hw", true);
  obs_data_set_default_bool(s,"decoder_chroma",false);
  obs_data_set_default_int(s, "speed", 100);
  obs_data_set_default_int(s, "buffer", 8);
  obs_data_set_default_bool(s, "restart", false);
  obs_data_set_default_bool(s, "auto_recover", true);
  obs_data_set_default_bool(s, "recover_clock_stalls", false);
  obs_data_set_default_bool(s, "resume_on_startup", true);
  obs_data_set_default_string(s, "queue", "[]");
  obs_data_set_default_bool(s, "auto_advance", false);
  obs_data_set_default_int(s, "repeat_mode", 0);
  obs_data_set_default_bool(s, "prefetch_next", false);
  obs_data_set_default_bool(s, "skip_unavailable", false);
  obs_data_set_default_bool(s, "remote_requests", false);
  obs_data_set_default_bool(s, "remote_controls", false);
}
obs_properties_t *properties(void *data) {
  auto p = obs_properties_create();
  obs_properties_set_flags(p, OBS_PROPERTIES_DEFER_UPDATE);
  obs_properties_add_text(p, "url", "Media URL", OBS_TEXT_DEFAULT);
  auto q = obs_properties_add_list(p, "height", "Maximum resolution",
                                   OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
  for (auto h : {360, 480, 720, 1080, 1440, 2160}) {
    auto title = QString::number(h) + "p";
    obs_property_list_add_int(q, qPrintable(title), h);
  }
  obs_properties_add_bool(p, "hw", "Hardware decoding");
  auto *chroma=obs_properties_add_bool(p,"decoder_chroma","Experimental decoder chroma reconstruction (reload source)");
  obs_property_set_long_description(chroma,
    "Requires separately built local chroma decoder companion. Applies on source creation or collection reload, not during current playback. "
    "Supported 8-bit SDR 4:2:0 frames are reconstructed before RGB conversion; unsupported frames pass unchanged. Hardware decoding preference is retained.");
  auto *self=static_cast<Source*>(data);
  obs_properties_add_text(p,"decoder_chroma_status",
      self&&self->chromaSelected?"Chroma decoder selected; only supported frames are reconstructed.":
      obs_source_get_display_name("streaming_media_chroma_decoder")?"Stock decoder selected; reload source after changing this option.":
      "Local chroma decoder companion unavailable; stock decoder is used.",OBS_TEXT_INFO);

  auto speed =
      obs_properties_add_int_slider(p, "speed", "Playback speed", 50, 200, 5);
  obs_property_int_set_suffix(speed, "%");
  auto buffer =
      obs_properties_add_int_slider(p, "buffer", "Network buffer", 0, 16, 1);
  obs_property_int_set_suffix(buffer, " MB");
  obs_properties_add_bool(p, "restart", "Restart on scene activation");
  obs_properties_add_bool(p, "auto_recover", "Recover interrupted playback");
  auto *repeat = obs_properties_add_list(p, "repeat_mode", "Repeat",
      OBS_COMBO_TYPE_LIST, OBS_COMBO_FORMAT_INT);
  obs_property_list_add_int(repeat, "Off", 0);
  obs_property_list_add_int(repeat, "One", 1);
  obs_property_list_add_int(repeat, "Queue (with Auto advance)", 2);
  auto *prefetch = obs_properties_add_bool(p,"prefetch_next","Pre-resolve next queued item (experimental)");
  obs_property_set_long_description(prefetch,
      "With Auto advance, resolve one upcoming finite item in the last 20 seconds. "
      "Does not pre-open the decoder. May use additional network traffic; live, TikTok and explicit playback proxy sessions are excluded.");
  auto *skip = obs_properties_add_bool(p, "skip_unavailable",
                                      "Skip private or removed items (with Auto advance)");
  obs_property_set_long_description(skip,
      "Off by default. With Auto advance, skip at most three consecutive items "
      "explicitly reported private or removed. Network, runtime, access and "
      "ambiguous failures stop normally. Manual Stop and Pause take precedence.");
  auto *clockRecovery = obs_properties_add_bool(p, "recover_clock_stalls",
                          "Recover stalled VOD clock (experimental)");
  obs_property_set_long_description(clockRecovery,
      "Requires Recover interrupted playback. Uses the existing two-attempt "
      "budget for a confirmed stalled VOD clock, never for live playback.");
  obs_properties_add_bool(p, "resume_on_startup",
                          "Resume playback on OBS startup");
  obs_properties_add_bool(p, "remote_requests",
                          "Accept WebSocket video requests");
  auto *remoteControl = obs_properties_add_bool(p,"remote_controls",
      "Allow trusted WebSocket playback and queue controls");
  obs_property_set_long_description(remoteControl,
      "Requires Accept WebSocket video requests. Off by default. "
      "Only enable for trusted authenticated OBS controllers.");
  return p;
}
obs_properties_t *audioProperties(void *data) {
  auto p = properties(data);
  obs_properties_remove_by_name(p, "height");
  obs_properties_remove_by_name(p, "hw");
  obs_properties_remove_by_name(p,"decoder_chroma");
  obs_properties_remove_by_name(p,"decoder_chroma_status");
  return p;
}
void *create(obs_data_t *settings, obs_source_t *parent) {
  auto s = new Source(parent);
  auto d = obs_data_create();
  obs_data_set_bool(d, "is_local_file", false);
  obs_data_set_bool(d, "restart_on_activate", false);
  obs_data_set_bool(d, "log_changes", false);
  const bool wantsChroma=!s->audioOnly&&obs_data_get_bool(settings,"decoder_chroma");
  if(wantsChroma&&obs_source_get_display_name("streaming_media_chroma_decoder")){
    s->child=obs_source_create_private("streaming_media_chroma_decoder","Streaming Media playback",d);
    if(s->child){
      calldata_t receipt;calldata_init(&receipt);
      s->chromaSelected=proc_handler_call(obs_source_get_proc_handler(s->child),"sm_chroma_decoder_v1",&receipt);
      calldata_free(&receipt);
      if(!s->chromaSelected){obs_source_release(s->child);s->child=nullptr;}
    }
  }
  if(!s->child){
    if(wantsChroma)blog(LOG_WARNING,"[streaming-media] Local chroma decoder unavailable; using stock decoder");
    s->child=obs_source_create_private("ffmpeg_source","Streaming Media playback",d);
  }
  obs_data_release(d);
  if (!s->child) {
    delete s;
    return nullptr;
  }
  if (!obs_source_add_active_child(parent, s->child)) {
    obs_source_release(s->child);
    s->child = nullptr;
    delete s;
    return nullptr;
  }
  s->audioHandoff = std::make_unique<AudioHandoff>(
      [s](const AudioPacket &p) { s->forwardAudio(p); });
  obs_source_set_audio_mixers(s->child, 0);
  obs_source_add_audio_capture_callback(s->child, Source::audio, s);
  signal_handler_connect(obs_source_get_signal_handler(s->child), "media_ended",
                         Source::childEnded, s);
  signal_handler_connect(obs_source_get_signal_handler(s->child), "update",
                         Source::childUpdated, s);
  auto proc = obs_source_get_proc_handler(parent);
  proc_handler_add(proc, "void mqr_source_actions_v1(out string json)",
                   Source::discoverActions, s);
  proc_handler_add(proc, "void mqr_source_action_v1(string id, out bool accepted)",
                   Source::invokeAction, s);
  proc_handler_add(proc,
                   "void streaming_media_command(string op, string url, int "
                   "row, int target)",
                   Source::commandProc, s);
#ifdef STREAMING_MEDIA_CORE_ONLY
  proc_handler_add(proc,
    "void streaming_media_queue_v1(string op, string url, int row, int target, string expected, out string requestId, out string status)",
    Source::checkedQueueProc,s);
  proc_handler_add(proc,"void streaming_media_queue_status_v1(out string json)",Source::queueStatusProc,s);
  s->publishQueueLocked(Source::queueSnapshot(
    MediaQueue::fromJson(QString::fromUtf8(obs_data_get_string(settings,"queue"))),
    QString::fromUtf8(obs_data_get_string(settings,"url")),
    obs_data_get_bool(settings,"auto_advance")));
#endif
  proc_handler_add(proc,
      "void streaming_media_snapshot_v1(int seenRev, out int rev, out bool full, "
      "out string url, out string queue, out string title, out string error, "
      "out string info, out bool autoAdvance, out int repeatMode, out int width, "
      "out int height, out string phase, out int sampleAgeMs, out int progressAgeMs, "
      "out int recoveryAttempts, out int episodes, out int observedMs, "
      "out int currentMs, out int queuedUs, out int overflowDrops)",
      Source::snapshotProc, s);
  proc_handler_add(proc,
                   "void streaming_media_status(out string title, out string "
                   "error, out int width, out int height)",
                   Source::statusProc, s);
  proc_handler_add(proc,
                   "void streaming_media_audio_health_v1(out int queuedUs, "
                   "out int overflowDrops)",
                   Source::audioHealthProc, s);
  proc_handler_add(proc,"void streaming_media_chroma_v1(out bool requested, out bool available, out bool selected, out int frames)",
                   Source::chromaStatusProc,s);
  proc_handler_add(proc,"void streaming_media_seek_activity_v1(out bool active)",
                   Source::seekActivityProc,s);
  proc_handler_add(proc,
                   "void streaming_media_playback_health_v1(out string phase, "
                   "out int sampleAgeMs, out int progressAgeMs, "
                   "out int recoveryAttempts)", Source::playbackHealthProc, s);
  proc_handler_add(proc,
                   "void streaming_media_buffering_health_v1(out int episodes, "
                   "out int observedMs, out int currentMs, out int sampleAgeMs)",
                   Source::bufferingHealthProc, s);
  proc_handler_add(proc,
                   "void streaming_media_preview(int seen, out int generation, "
                   "out int width, out int height, out string pixels)",
                   Source::previewProc, s);
  proc_handler_add(proc, "void streaming_media_info(out string json)",
                   Source::infoProc, s);
  proc_handler_add(proc,
      "void streaming_media_moderate_v1(string op, string expected, int row, int target, out string requestId, out string status)",
      Source::moderateProc,s);
  proc_handler_add(proc,
                   "void streaming_media_submit(string url, out string "
                   "requestId, out string status)",
                   Source::submitProc, s);
  proc_handler_add(proc,
                   "void streaming_media_request_status(string requestId, out "
                   "string status)",
                   Source::requestStatusProc, s);
  proc_handler_add(proc,
                   "void streaming_media_import(string urls, bool play, out "
                   "string requestId)",
                   Source::importProc, s);
  s->worker = std::thread([s] { s->run(); });
  s->update(settings, true);
  // Legacy collections stored the bookmark in editable settings. Read it
  // once on creation, then remove it before any Properties snapshot.
  obs_data_unset_user_value(settings, "resume_bookmark");
  return s;
}
Source *self(void *p) { return static_cast<Source *>(p); }
void destroy(void *p) { delete self(p); }
void update(void *p, obs_data_t *s) { self(p)->update(s); }
void tick(void *p, float) { self(p)->tick(); }
void render(void *p, gs_effect_t *) {
  auto s = self(p);
  if (s->accept && !s->resumeGate)
    obs_source_video_render(s->child);
}
uint32_t width(void *p) {
  auto s = self(p);
  return s->accept ? s->videoWidth.load() : 0;
}
uint32_t height(void *p) {
  auto s = self(p);
  return s->accept ? s->videoHeight.load() : 0;
}
enum gs_color_space color(void *p, size_t n,
                          const enum gs_color_space *preferred) {
  return obs_source_get_color_space(self(p)->child, n, preferred);
}
void children(void *p, obs_source_enum_proc_t cb, void *param) {
  auto s = self(p);
  cb(s->parent, s->child, param);
}
enum obs_media_state state(void *p) {
  auto s = self(p);
  if (s->loading || s->resumeGate)
    return OBS_MEDIA_STATE_OPENING;
  if (s->failed)
    return OBS_MEDIA_STATE_ERROR;
  if (s->finished)
    return OBS_MEDIA_STATE_ENDED;
  if (!s->accept)
    return OBS_MEDIA_STATE_STOPPED;
  return obs_source_media_get_state(s->child);
}
int64_t duration(void *p) {
  auto s = self(p);
  if (!s->accept)
    return s->finalDuration.load();
  return s->segmentVod
             ? s->segmentDuration.load()
             : kickClipDuration(obs_source_media_get_duration(s->child),
                                s->kickClipReportedDuration.load());
}
int64_t time(void *p) {
  auto s = self(p);
  if (!s->accept)
    return s->finalDuration.load();
  auto raw = obs_source_media_get_time(s->child);
  return s->finiteHlsClock
             ? s->vodClock.position(raw) + (s->segmentVod && s->vodClock.ready()
                                                ? s->segmentStart.load()
                                                : 0)
             : raw;
}
void seek(void *p, int64_t ms) {
  auto s = self(p);
  if (s->accept && !s->resumeGate &&
      (!s->finiteHlsClock || s->vodClock.ready())) {
    s->invalidateLookahead();
    if (s->segmentVod) {
      std::lock_guard<std::mutex> lock(s->mutex);
      s->pendingSegmentSeek = std::make_pair(
          s->epoch.load(),
          std::clamp<int64_t>(ms, 0,
                              std::max<int64_t>(0, s->segmentDuration - 1)));
      return;
    }
    ++s->healthSeekSerial;
    s->seekActivity.request(Source::nowMs(),s->epoch.load());
    s->progress.seek(ms);
    obs_source_media_set_time(s->child,
                              s->finiteHlsClock ? s->vodClock.target(ms) : ms);
  }
}
// libobs dispatches native media actions on obs_source_video_tick before
// invoking our video_tick callback; keep their FIFO ordering there.
void restart(void *p) { self(p)->reload(); }
void stop(void *p) {
  self(p)->cancel();
  self(p)->markStopped();
}
void next(void *p) { self(p)->enqueue({"next", {}, -1, -1}); }
void pause(void *p, bool paused) { self(p)->setPaused(paused); }
void activate(void *p) {
  auto s = self(p);
  bool r;
  {
    std::lock_guard<std::mutex> l(s->mutex);
    r = s->current.restart;
  }
  if (s->skipInitialActivation.exchange(false))
    return;
  if (r && !s->loading)
    s->reload();
}
} // namespace
#ifdef STREAMING_MEDIA_CORE_ONLY
namespace {
std::unique_ptr<QCoreApplication> coreApplication;
int coreArgc=1;
char coreName[]="streaming-media-core";
char* coreArgv[]={coreName,nullptr};
}
MODULE_EXPORT int streaming_media_core_abi(void){return 2;}
// Returns a canonical public provider URL allocated with libobs's allocator.
// The host must bfree it. Validation and allowlist remain owned by this plugin.
MODULE_EXPORT char* streaming_media_core_url(const char* url,bool audioOnly){
  const auto value=QString::fromUtf8(url?url:"");
  if(!validSourceMediaUrl(value,audioOnly))return nullptr;
  return bstrdup(qPrintable(canonicalMediaUrl(value)));
}
#endif
bool obs_module_load(void) {
#ifdef STREAMING_MEDIA_CORE_ONLY
  if(!QCoreApplication::instance())
    coreApplication=std::make_unique<QCoreApplication>(coreArgc,coreArgv);
#endif
  const int reclaimed = OwnedMediaTemp::sweep();
  if (reclaimed)
    blog(LOG_INFO, "[streaming-media] Reclaimed %d stale temporary media directories", reclaimed);
  const auto networkEnv = QProcessEnvironment::systemEnvironment();
  const auto configuredProxy = playbackProxy(networkEnv);
  if (configuredProxy && !configuredProxy->isEmpty() &&
      loopbackHlsEnabled(networkEnv)) {
    auto server = std::make_shared<PlaylistServer>();
    std::lock_guard<std::mutex> lock(playlistServerMutex);
    playlistServer = std::move(server);
  }
  obs_source_info i{};
  i.id = "streaming_media_youtube";
  i.type = OBS_SOURCE_TYPE_INPUT;
  i.output_flags = OBS_SOURCE_VIDEO | OBS_SOURCE_AUDIO |
                   OBS_SOURCE_CUSTOM_DRAW | OBS_SOURCE_CONTROLLABLE_MEDIA |
                   OBS_SOURCE_SRGB;
  i.get_name = name;
  i.create = create;
  i.destroy = destroy;
  i.update = update;
  i.save = [](void *p, obs_data_t *settings) {
    self(p)->saveBookmark(settings);
  };
  i.load = [](void *p, obs_data_t *settings) {
    self(p)->restorePrivateBookmark(settings);
  };
  i.get_defaults = defaults;
  i.get_properties = properties;
  i.video_tick = tick;
  i.video_render = render;
  i.get_width = width;
  i.get_height = height;
  i.video_get_color_space = color;
  i.enum_active_sources = children;
  i.activate = activate;
  i.media_get_state = state;
  i.media_get_duration = duration;
  i.media_get_time = time;
  i.media_set_time = seek;
  i.media_restart = restart;
  i.media_stop = stop;
  i.media_next = next;
  i.media_play_pause = pause;
  i.icon_type = OBS_ICON_TYPE_MEDIA;
  obs_register_source(&i);
  i.id = "streaming_media_audio";
  i.output_flags = OBS_SOURCE_AUDIO | OBS_SOURCE_CONTROLLABLE_MEDIA;
  i.get_name = audioName;
  i.get_properties = audioProperties;
  i.video_render = nullptr;
  i.get_width = nullptr;
  i.get_height = nullptr;
  i.video_get_color_space = nullptr;
  i.icon_type = OBS_ICON_TYPE_AUDIO_OUTPUT;
  obs_register_source(&i);
#ifndef STREAMING_MEDIA_CORE_ONLY
  registerAsyncImageSource();
  registerMediaDock(bundlePath(), managedPath());
#endif
  blog(LOG_INFO, "[streaming-media] Loaded 0.6.0");
  return true;
}

void obs_module_post_load(void) {
#ifndef STREAMING_MEDIA_CORE_ONLY
  registerMediaWebsocket();
#endif
}
void obs_module_unload(void) {
  {
    std::lock_guard<std::mutex> lock(playlistServerMutex);
    playlistServer.reset();
  }
#ifdef STREAMING_MEDIA_CORE_ONLY
  (void)coreApplication.release();
#else
  unregisterMediaWebsocket();
  unregisterMediaDock();
#endif
}
