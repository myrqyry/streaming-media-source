#pragma once
#include <cstdint>
#include <mutex>

enum class PlaybackPhase {
  Unknown, Idle, Opening, Starting, Playing, Paused, Buffering,
  LiveUnverified, ClockStalled, Recovering, Ended, Error
};
inline const char *playbackPhaseName(PlaybackPhase phase) {
  switch (phase) {
  case PlaybackPhase::Idle: return "idle";
  case PlaybackPhase::Opening: return "opening";
  case PlaybackPhase::Starting: return "starting";
  case PlaybackPhase::Playing: return "playing";
  case PlaybackPhase::Paused: return "paused";
  case PlaybackPhase::Buffering: return "buffering";
  case PlaybackPhase::LiveUnverified: return "live_unverified";
  case PlaybackPhase::ClockStalled: return "clock_stalled";
  case PlaybackPhase::Recovering: return "recovering";
  case PlaybackPhase::Ended: return "ended";
  case PlaybackPhase::Error: return "error";
  default: return "unknown";
  }
}
struct PlaybackHealthSnapshot {
  PlaybackPhase phase = PlaybackPhase::Unknown;
  int64_t ageMs = -1, progressAgeMs = -1;
  int attempts = 0;
};
// Tick-owned observations; readers copy a small coherent snapshot. A clock
// stall is evidence about the VOD decoder clock, not network or frame health.
class PlaybackHealth {
  static constexpr int64_t staleMs = 2000, stallMs = 5000;
  mutable std::mutex mutex;
  uint64_t generation = 0, seek = 0;
  int64_t sampledAt = -1, lastPosition = -1, advancedAt = -1;
  PlaybackPhase input = PlaybackPhase::Unknown;
  PlaybackHealthSnapshot latest;
public:
  void observe(int64_t now, uint64_t gen, uint64_t seekSerial,
               PlaybackPhase phase, int64_t position, int attempts = 0) {
    std::lock_guard<std::mutex> lock(mutex);
    const bool continuous = sampledAt >= 0 && now >= sampledAt &&
                            now - sampledAt <= staleMs &&
                            generation == gen && seek == seekSerial &&
                            input == PlaybackPhase::Playing &&
                            phase == PlaybackPhase::Playing;
    if (!continuous || position < lastPosition)
      advancedAt = -1;
    else if (position > lastPosition)
      advancedAt = now;
    lastPosition = position;
    generation = gen;
    seek = seekSerial;
    sampledAt = now;
    input = phase;
    latest = {phase, 0, advancedAt < 0 ? -1 : now - advancedAt, attempts};
    if (phase == PlaybackPhase::Playing)
      latest.phase = advancedAt < 0 ? PlaybackPhase::Starting :
          (latest.progressAgeMs >= stallMs ? PlaybackPhase::ClockStalled
                                          : PlaybackPhase::Playing);
  }
  PlaybackHealthSnapshot read(int64_t now, uint64_t gen, uint64_t seekSerial) const {
    std::lock_guard<std::mutex> lock(mutex);
    if (sampledAt < 0 || generation != gen || seek != seekSerial || now < sampledAt ||
        now - sampledAt > staleMs)
      return {};
    auto snapshot = latest;
    snapshot.ageMs = now - sampledAt;
    if (snapshot.progressAgeMs >= 0)
      snapshot.progressAgeMs += snapshot.ageMs;
    return snapshot;
  }
};
