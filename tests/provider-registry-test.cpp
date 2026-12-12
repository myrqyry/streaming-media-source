#include "media-queue.hpp"
#include "playlist-metadata.hpp"
#include "resolver.hpp"
#include <QCoreApplication>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSet>
#include <cstdio>
#include <cstdlib>
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  // Capture the public routing contract before changing implementation.
  const QStringList urls{
      "https://www.youtube.com/watch?v=aqz-KE-bpKQ",
      "https://youtu.be/aqz-KE-bpKQ",
      "https://www.youtube.com/",
      "https://www.twitch.tv/Example",
      "https://www.twitch.tv/videos/123",
      "https://clips.twitch.tv/Example",
      "https://www.twitch.tv/Example/clip/Example",
      "https://www.kick.com/Example",
      "https://kick.com/Example/videos/12345678-1234-1234-1234-123456789abc",
      "https://kick.com/example/clips/clip_12345678901234567890123456",
      "https://soundcloud.com/artist/song?utm_source=test",
      "https://artist.bandcamp.com/track/song",
      "https://www.tiktok.com/@creator/video/1234567890123456789",
      "https://soundcloud.com/artist/sets/album",
      "https://artist.bandcamp.com/album/song",
      "https://www.twitch.tv/directory",
      "https://kick.com/categories",
      "https://example.invalid/",
      ""};
  QJsonArray routes;
  for (const auto &url : urls)
    routes.append(QJsonObject{{"url", url},
                              {"provider", int(mediaProvider(url))},
                              {"canonical", canonicalProviderUrl(url)},
                              {"media", canonicalMediaUrl(url)},
                              {"extractor", providerExtractor(url)},
                              {"key", providerExtractorKey(url)},
                              {"label", mediaLabel(url)},
                              {"audio", validSourceMediaUrl(url, true)},
                              {"video", validSourceMediaUrl(url, false)}});
  // Frozen pre-refactor expectations. Bit n represents MediaProvider n.
  // Each row records the accepted provider mask for media / thumbnails,
  // for plain HTTPS, fragment, default port and nondefault port respectively.
  struct HostContract {
    const char *host;
    unsigned media[4], thumbnail[4];
  };
  const HostContract contracts[] = {
      {"googlevideo.com", {2, 2, 2, 0}, {0, 0, 0, 0}},
      {"r.googlevideo.com", {2, 2, 2, 0}, {0, 0, 0, 0}},
      {"example.ttvnw.net", {4, 4, 4, 0}, {0, 0, 0, 0}},
      {"ttvnw.net", {0, 0, 0, 0}, {0, 0, 0, 0}},
      {"example.twitchcdn.net", {4, 4, 4, 0}, {0, 0, 0, 0}},
      {"twitchcdn.net", {0, 0, 0, 0}, {0, 0, 0, 0}},
      {"clips-media-assets2.twitch.tv", {4, 4, 4, 0}, {0, 0, 0, 0}},
      {"clips-media-assets.twitch.tv", {4, 4, 4, 0}, {0, 0, 0, 0}},
      {"d1ndex63qxojbr.cloudfront.net", {4, 4, 4, 0}, {0, 0, 0, 0}},
      {"d2nvs31859zcd8.cloudfront.net", {4, 4, 4, 0}, {0, 0, 0, 0}},
      {"example.live-video.net", {8, 8, 8, 0}, {0, 0, 0, 0}},
      {"live-video.net", {0, 0, 0, 0}, {0, 0, 0, 0}},
      {"stream.kick.com", {8, 8, 8, 0}, {8, 0, 8, 0}},
      {"clips.kick.com", {8, 8, 8, 0}, {8, 0, 8, 0}},
      {"d26yk4zpyhjeeq.cloudfront.net", {8, 8, 8, 0}, {0, 0, 0, 0}},
      {"cf-media.sndcdn.com", {16, 16, 16, 0}, {0, 0, 0, 0}},
      {"playback.media-streaming.soundcloud.cloud",
       {16, 16, 16, 0},
       {0, 0, 0, 0}},
      {"t4.bcbits.com", {32, 32, 32, 0}, {0, 0, 0, 0}},
      {"v16-webapp-prime.us.tiktok.com", {64, 0, 64, 0}, {0, 0, 0, 0}},
      {"v19-webapp-prime.us.tiktok.com", {64, 0, 64, 0}, {0, 0, 0, 0}},
      {"p16-common-sign.tiktokcdn-us.com", {0, 0, 0, 0}, {64, 0, 64, 0}},
      {"p19-common-sign.tiktokcdn-us.com", {0, 0, 0, 0}, {64, 0, 64, 0}},
      {"i1.sndcdn.com", {0, 0, 0, 0}, {16, 0, 16, 0}},
      {"f4.bcbits.com", {0, 0, 0, 0}, {32, 0, 32, 0}},
      {"static-cdn.jtvnw.net", {0, 0, 0, 0}, {4, 0, 4, 0}},
      {"i.ytimg.com", {0, 0, 0, 0}, {2, 0, 2, 0}},
      {"i9.ytimg.com", {0, 0, 0, 0}, {2, 0, 2, 0}},
      {"example.invalid", {0, 0, 0, 0}, {0, 0, 0, 0}},
  };
  const auto expectedRoutes =
      QJsonDocument::fromJson(
          R"ROUTES([
  {"audio":true,"canonical":"","extractor":"","key":"","label":"aqz-KE-bpKQ","media":"https://www.youtube.com/watch?v=aqz-KE-bpKQ","provider":1,"url":"https://www.youtube.com/watch?v=aqz-KE-bpKQ","video":true},
  {"audio":true,"canonical":"","extractor":"","key":"","label":"aqz-KE-bpKQ","media":"https://www.youtube.com/watch?v=aqz-KE-bpKQ","provider":1,"url":"https://youtu.be/aqz-KE-bpKQ","video":true},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":1,"url":"https://www.youtube.com/","video":false},
  {"audio":false,"canonical":"https://www.twitch.tv/example","extractor":"twitch:stream","key":"TwitchStream","label":"Twitch · example","media":"https://www.twitch.tv/example","provider":2,"url":"https://www.twitch.tv/Example","video":true},
  {"audio":false,"canonical":"https://www.twitch.tv/videos/123","extractor":"twitch:vod","key":"TwitchVod","label":"Twitch VOD · 123","media":"https://www.twitch.tv/videos/123","provider":2,"url":"https://www.twitch.tv/videos/123","video":true},
  {"audio":false,"canonical":"https://clips.twitch.tv/Example","extractor":"twitch:clips","key":"TwitchClips","label":"Twitch clip · Example","media":"https://clips.twitch.tv/Example","provider":2,"url":"https://clips.twitch.tv/Example","video":true},
  {"audio":false,"canonical":"https://clips.twitch.tv/Example","extractor":"twitch:clips","key":"TwitchClips","label":"Twitch clip · Example","media":"https://clips.twitch.tv/Example","provider":2,"url":"https://www.twitch.tv/Example/clip/Example","video":true},
  {"audio":false,"canonical":"https://kick.com/example","extractor":"kick:live","key":"Kick","label":"Kick · example","media":"https://kick.com/example","provider":3,"url":"https://www.kick.com/Example","video":true},
  {"audio":false,"canonical":"https://kick.com/example/videos/12345678-1234-1234-1234-123456789abc","extractor":"kick:vod","key":"KickVOD","label":"Kick VOD · example/videos/12345678-1234-1234-1234-123456789abc","media":"https://kick.com/example/videos/12345678-1234-1234-1234-123456789abc","provider":3,"url":"https://kick.com/Example/videos/12345678-1234-1234-1234-123456789abc","video":true},
  {"audio":false,"canonical":"https://kick.com/example/clips/clip_12345678901234567890123456","extractor":"kick:clip","key":"KickClip","label":"Kick clip · example/clips/clip_12345678901234567890123456","media":"https://kick.com/example/clips/clip_12345678901234567890123456","provider":3,"url":"https://kick.com/example/clips/clip_12345678901234567890123456","video":true},
  {"audio":true,"canonical":"https://soundcloud.com/artist/song","extractor":"soundcloud","key":"Soundcloud","label":"SoundCloud · artist/song","media":"https://soundcloud.com/artist/song","provider":4,"url":"https://soundcloud.com/artist/song?utm_source=test","video":false},
  {"audio":true,"canonical":"https://artist.bandcamp.com/track/song","extractor":"bandcamp","key":"Bandcamp","label":"Bandcamp · song","media":"https://artist.bandcamp.com/track/song","provider":5,"url":"https://artist.bandcamp.com/track/song","video":false},
  {"audio":false,"canonical":"https://www.tiktok.com/@creator/video/1234567890123456789","extractor":"tiktok","key":"TikTok","label":"TikTok · @creator","media":"https://www.tiktok.com/@creator/video/1234567890123456789","provider":6,"url":"https://www.tiktok.com/@creator/video/1234567890123456789","video":true},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":0,"url":"https://soundcloud.com/artist/sets/album","video":false},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":0,"url":"https://artist.bandcamp.com/album/song","video":false},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":0,"url":"https://www.twitch.tv/directory","video":false},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":0,"url":"https://kick.com/categories","video":false},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":0,"url":"https://example.invalid/","video":false},
  {"audio":false,"canonical":"","extractor":"","key":"","label":"","media":"","provider":0,"url":"","video":false}
])ROUTES")
          .array();
  if (routes != expectedRoutes) {
    std::fprintf(stderr, "Provider URL routing contract changed\n");
    return 1;
  }
  const QStringList suffixes{"/asset", "/asset#fragment", ":443/asset",
                             ":8443/asset"};
  int decisions = 0;
  for (const auto &entry : contracts)
    for (int i = 0; i < suffixes.size(); ++i) {
      const auto url =
          "https://" + QString::fromLatin1(entry.host) + suffixes[i];
      for (auto provider : {MediaProvider::Unknown, MediaProvider::YouTube,
                            MediaProvider::Twitch, MediaProvider::Kick,
                            MediaProvider::SoundCloud, MediaProvider::Bandcamp,
                            MediaProvider::TikTok}) {
        const auto bit = 1u << int(provider);
        if (validMediaUrl(url, provider) != bool(entry.media[i] & bit) ||
            validThumbnailUrl(url, provider) !=
                bool(entry.thumbnail[i] & bit)) {
          std::fprintf(stderr, "Provider host contract changed\n");
          return 1;
        }
        decisions += 2;
      }
    }
  QSet<int> ids;
  for (const auto &spec : providerRegistry()) {
    if (!spec.displayName || !spec.canonicalize || !spec.extractor ||
        !spec.extractorKey || !spec.mediaHost || !spec.thumbnailHost ||
        !spec.label || providerSpec(spec.id) != &spec ||
        ids.contains(int(spec.id)) || spec.id == MediaProvider::Unknown)
      return 1;
    ids.insert(int(spec.id));
  }
  if (ids.size() != 6 || providerSpec(MediaProvider::Unknown))
    return 1;
  std::printf("PROVIDER_REGISTRY_PASS routes=%lld host_decisions=%d\n",
              static_cast<long long>(routes.size()), decisions);
}
