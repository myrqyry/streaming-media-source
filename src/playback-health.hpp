#pragma once
#include <cstdint>
#include <mutex>

enum class PlaybackPhase {
  Unknown, Idle, Opening, Starting, Playing, Paused, Buffering,
  LiveUnverified, ClockStalled, Recovering, Ended, Error, StartupStalled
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
  case PlaybackPhase::StartupStalled: return "startup_stalled";
  case PlaybackPhase::Recovering: return "recovering";
  case PlaybackPhase::Ended: return "ended";
  case PlaybackPhase::Error: return "error";
  default: return "unknown";
  }
}
inline bool shouldRecoverClockStall(PlaybackPhase phase, bool recoveryEnabled,
                                   bool clockRecoveryEnabled, bool live,
                                   bool paused, bool pendingAction) {
  return recoveryEnabled && clockRecoveryEnabled && !live && !paused &&
         !pendingAction && (phase == PlaybackPhase::ClockStalled ||
                            phase == PlaybackPhase::StartupStalled);
}
struct PlaybackHealthSnapshot {
  PlaybackPhase phase = PlaybackPhase::Unknown;
  int64_t ageMs = -1, progressAgeMs = -1;
  int attempts = 0;
  int64_t bufferingEpisodes = -1, bufferingObservedMs = -1, currentBufferingMs = -1;
};
// Tick-owned observations; readers copy a small coherent snapshot. A clock
// stall is evidence about the VOD decoder clock, not network or frame health.
class PlaybackHealth {
  static constexpr int64_t staleMs = 2000, stallMs = 5000, startupStallMs = 10000;
  mutable std::mutex mutex;
  uint64_t generation = 0, seek = 0;
  int64_t sampledAt = -1, lastPosition = -1, advancedAt = -1, startupAt = -1;
  PlaybackPhase input = PlaybackPhase::Unknown;
  PlaybackHealthSnapshot latest;
  int64_t bufferingEpisodes = 0, bufferingObservedMs = 0, currentBufferingMs = -1;
public:
  void observe(int64_t now, uint64_t gen, uint64_t seekSerial,
               PlaybackPhase phase, int64_t position, int attempts = 0,
               bool vodClockExpected = true) {
    std::lock_guard<std::mutex> lock(mutex);
    const bool sameEpoch = sampledAt >= 0 && now >= sampledAt &&
                           now - sampledAt <= staleMs &&
                           generation == gen && seek == seekSerial;
    // Count only intervals bracketed by actual buffering observations.
    // A sampling gap splits an observed episode, never invents its duration.
    if (sampledAt < 0 || generation != gen || seek != seekSerial || now < sampledAt) {
      bufferingEpisodes = bufferingObservedMs = 0;
      currentBufferingMs = -1;
    }
    if (phase == PlaybackPhase::Buffering) {
      if (sameEpoch && input == PlaybackPhase::Buffering) {
        const auto delta = now - sampledAt;
        bufferingObservedMs += delta;
        currentBufferingMs += delta;
      } else {
        ++bufferingEpisodes;
        currentBufferingMs = 0;
      }
    } else {
      currentBufferingMs = -1;
    }
    const bool continuous = sameEpoch && vodClockExpected &&
                            input == PlaybackPhase::Playing &&
                            phase == PlaybackPhase::Playing;
    const bool expectingClock = vodClockExpected &&
        (phase == PlaybackPhase::Starting || phase == PlaybackPhase::Playing);
    if (!expectingClock)
      startupAt = -1;
    else if (!sameEpoch || startupAt < 0 || position < lastPosition ||
             (input == PlaybackPhase::Playing && phase == PlaybackPhase::Starting))
      startupAt = now;
    if (!continuous || position < lastPosition)
      advancedAt = -1;
    else if (position > lastPosition)
      advancedAt = now;
    lastPosition = position;
    generation = gen;
    seek = seekSerial;
    sampledAt = now;
    input = phase;
    latest = {phase, 0, advancedAt < 0 ? -1 : now - advancedAt, attempts,
              bufferingEpisodes, bufferingObservedMs, currentBufferingMs};
    if (expectingClock) {
      if (advancedAt < 0)
        latest.phase = now - startupAt >= startupStallMs
                           ? PlaybackPhase::StartupStalled : PlaybackPhase::Starting;
      else
        latest.phase = latest.progressAgeMs >= stallMs
                           ? PlaybackPhase::ClockStalled : PlaybackPhase::Playing;
    }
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

// Bounded presentation hint for an admitted direct seek, not a decoder
// completion signal. Epoch changes invalidate it without touching playback.
class SeekActivity {
  mutable std::mutex mutex;
  uint64_t generation=0;
  int64_t requestedAt=-1;
public:
  void request(int64_t now,uint64_t gen) {
    std::lock_guard<std::mutex> lock(mutex);
    generation=gen;requestedAt=now;
  }
  void clear() {
    std::lock_guard<std::mutex> lock(mutex);
    requestedAt=-1;
  }
  bool active(int64_t now,uint64_t gen) const {
    std::lock_guard<std::mutex> lock(mutex);
    return requestedAt>=0&&gen==generation&&now>=requestedAt&&now-requestedAt<750;
  }
};
