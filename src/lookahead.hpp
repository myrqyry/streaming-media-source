#pragma once
#include "resolver.hpp"
#include "media-queue.hpp"

struct LookaheadKey {
  QString url;
  int height;
  bool hw;
  int speed, buffer;
  bool audioOnly;
  QByteArray route;
  QString engine;
  uint64_t generation;
  bool operator==(const LookaheadKey &other) const {
    return url==other.url && height==other.height && hw==other.hw &&
      speed==other.speed && buffer==other.buffer && audioOnly==other.audioOnly &&
      route==other.route && engine==other.engine && generation==other.generation;
  }
};
inline bool lookaheadEligible(bool enabled,bool autoAdvance,RepeatMode mode,
    bool live,bool playing,qint64 duration,qint64 position,
    const QString &current,const QString &next,bool audioOnly) {
  if(!enabled||!autoAdvance||mode==RepeatMode::One||live||!playing||
     duration<=30000||position<duration-20000||position>=duration||
     !validSourceMediaUrl(next,audioOnly)||
     canonicalMediaUrl(current)==canonicalMediaUrl(next))return false;
  const auto provider=mediaProvider(next);
  const auto extractor=providerExtractor(next);
  return provider==MediaProvider::YouTube||provider==MediaProvider::SoundCloud||
      provider==MediaProvider::Bandcamp||extractor=="twitch:vod"||
      extractor=="twitch:clips"||extractor=="kick:vod"||extractor=="kick:clip";
}
inline bool lookaheadResultUsable(const Media &media,const LookaheadKey &saved,
    const LookaheadKey &wanted,qint64 resolvedAt,qint64 now) {
  return saved==wanted&&!saved.route.isEmpty()&&!saved.engine.isEmpty()&&
    now>=resolvedAt&&now-resolvedAt<60000&&media.error.isEmpty()&&!media.live&&
    !media.temporaryMedia&&!media.playlistLease&&media.playbackProxy.isEmpty()&&
    (!media.direct.isEmpty()||!media.manifest.isEmpty());
}
