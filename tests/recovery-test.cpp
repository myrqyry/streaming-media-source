#include "media-recovery.hpp"
#include "playback-health.hpp"
#include <cstdlib>
#include <iostream>
#include <string>
static void check(bool ok, const char *msg) {
  if (!ok) {
    std::cerr << msg << '\n';
    std::exit(1);
  }
}
int main() {
  RecoveryPlan plan;
  check(!plan.schedule(100, 12000, false, false), "disabled recovery");
  check(plan.schedule(100, 12000, false, true), "first retry scheduled");
  check(!plan.take(1099), "first retry waits one second");
  auto first = plan.take(1100);
  check(first && first->position == 12000 && first->attempt == 1,
        "first retry preserves VOD position");
  check(!plan.take(2000), "retry consumed once");
  check(plan.schedule(3000, 14000, false, true), "second retry scheduled");
  check(!plan.take(5999), "second retry waits three seconds");
  auto second = plan.take(6000);
  check(second && second->position == 14000 && second->attempt == 2,
        "second retry preserves newer position");
  check(!plan.schedule(7000, 16000, false, true), "budget exhausted");
  plan.reset();
  check(plan.schedule(8000, 14000, true, true), "new live session can retry");
  auto live = plan.take(9000);
  check(live && live->position == 0, "live never seeks");
  plan.reset();
  check(plan.schedule(10000, 9000, false, true), "pending recovery");
  plan.reset();
  check(!plan.take(20000) && plan.attempts() == 0,
        "manual stop or new source cancels recovery");
  SeekActivity seek;
  check(!seek.active(100,1), "no seek request");
  seek.request(100,1);
  check(seek.active(100,1)&&seek.active(849,1)&&!seek.active(850,1), "bounded direct seek grace");
  seek.request(700,1);
  check(seek.active(1449,1)&&!seek.active(1450,1), "repeated seek extends grace");
  check(!seek.active(701,2)&&!seek.active(699,1), "generation and backward clock reject");
  seek.clear();
  check(!seek.active(701,1), "cancel clears seek hint");
  PlaybackHealth health;
  using Phase = PlaybackPhase;
  check(health.read(0, 1, 0).phase == Phase::Unknown, "no sample is unknown");
  health.observe(100, 1, 0, Phase::Playing, 1000);
  check(health.read(100, 1, 0).phase == Phase::Starting, "unconfirmed VOD clock");
  health.observe(200, 1, 0, Phase::Playing, 1100);
  check(health.read(200, 1, 0).phase == Phase::Playing, "observed clock advance");
  for (int64_t t : {1200, 2200, 3200, 4200})
    health.observe(t, 1, 0, Phase::Playing, 1100);
  health.observe(5199, 1, 0, Phase::Playing, 1100);
  check(health.read(5199, 1, 0).phase == Phase::Playing, "stall grace");
  health.observe(5200, 1, 0, Phase::Playing, 1100);
  check(health.read(5200, 1, 0).phase == Phase::ClockStalled, "stationary VOD clock");
  check(health.read(7201, 1, 1).phase == Phase::Unknown, "stale data fails closed");
  check(health.read(5200, 2, 0).phase == Phase::Unknown, "old epoch fails closed");
  health.observe(5300, 1, 0, Phase::Playing, 1200);
  check(health.read(5300, 1, 0).phase == Phase::Playing, "clock recovery");
  check(health.read(5300, 1, 1).phase == Phase::Unknown, "seek invalidates previous snapshot immediately");
  health.observe(5400, 1, 1, Phase::Playing, 9000);
  check(health.read(5400, 1, 1).phase == Phase::Starting, "seek resets evidence");
  health.observe(5500, 1, 1, Phase::Paused, 9000);
  health.observe(15000, 1, 1, Phase::Paused, 9000);
  check(health.read(15000, 1, 1).phase == Phase::Paused, "pause is not a stall");
  health.observe(15100, 1, 1, Phase::LiveUnverified, 9000);
  health.observe(25000, 1, 1, Phase::LiveUnverified, 9000);
  check(health.read(25000, 1, 1).phase == Phase::LiveUnverified, "live clock is not proof");
  health.observe(25010, 1, 1, Phase::Playing, 9000);
  health.observe(25020, 1, 1, Phase::Playing, 9100);
  health.observe(31000, 1, 1, Phase::Playing, 9100);
  check(health.read(31000, 1, 1).phase == Phase::Starting, "sampling gap resets stall evidence");
  health.observe(31100, 2, 0, Phase::Recovering, 0, 1);
  auto snapshot = health.read(31200, 2, 0);
  check(snapshot.phase == Phase::Recovering && snapshot.ageMs == 100 &&
        snapshot.attempts == 1, "retry status and timestamp");
  // A decoder which claims PLAYING but never advances must not remain
  // indefinitely indistinguishable from ordinary startup.
  PlaybackHealth startup;
  for (int64_t t = 0; t < 10000; t += 1000)
    startup.observe(t, 1, 0, Phase::Starting, 0);
  check(startup.read(9000, 1, 0).phase == Phase::Starting, "startup grace");
  startup.observe(10000, 1, 0, Phase::Starting, 0);
  check(std::string(playbackPhaseName(startup.read(10000, 1, 0).phase)) ==
            "startup_stalled", "never advancing decoder is diagnosed");
  check(startup.read(10000, 1, 0).progressAgeMs == -1,
        "startup stall must not invent a last advance");
  startup.observe(11000, 1, 0, Phase::Playing, 100);
  startup.observe(12000, 1, 0, Phase::Playing, 200);
  check(startup.read(12000, 1, 0).phase == Phase::Playing, "startup recovers");
  PlaybackHealth seekStart;
  for (int64_t t = 0; t <= 10000; t += 1000)
    seekStart.observe(t, 1, 0, Phase::Playing, 100);
  check(std::string(playbackPhaseName(seekStart.read(10000, 1, 0).phase)) ==
            "startup_stalled", "positive but never advancing clock");
  seekStart.observe(11000, 1, 1, Phase::Playing, 100);
  check(seekStart.read(11000, 1, 1).phase == Phase::Starting, "seek restarts startup grace");
  seekStart.observe(21000, 1, 1, Phase::Playing, 100);
  check(seekStart.read(21000, 1, 1).phase == Phase::Starting, "gap restarts startup grace");
  PlaybackHealth liveStart;
  for (int64_t t = 0; t <= 12000; t += 1000)
    liveStart.observe(t, 1, 0, Phase::Starting, 0, 0, false);
  check(liveStart.read(12000, 1, 0).phase == Phase::Starting,
        "live startup cannot diagnose VOD clock stall");
  PlaybackHealth interrupted;
  for (int64_t t = 0; t < 10000; t += 1000)
    interrupted.observe(t, 1, 0, Phase::Starting, 0);
  interrupted.observe(10000, 1, 0, Phase::Paused, 0);
  interrupted.observe(11000, 1, 0, Phase::Starting, 0);
  check(interrupted.read(11000, 1, 0).phase == Phase::Starting, "pause restarts grace");
  interrupted.observe(12000, 2, 0, Phase::Starting, 0);
  check(interrupted.read(12000, 2, 0).phase == Phase::Starting, "source change restarts grace");
  check(shouldRecoverClockStall(Phase::ClockStalled, true, true, false, false, false),
        "opted-in confirmed VOD stall");
  check(shouldRecoverClockStall(Phase::StartupStalled, true, true, false, false, false),
        "opted-in startup stall");
  check(!shouldRecoverClockStall(Phase::ClockStalled, true, false, false, false, false),
        "clock recovery is opt-in");
  check(!shouldRecoverClockStall(Phase::ClockStalled, false, true, false, false, false),
        "master recovery switch wins");
  check(!shouldRecoverClockStall(Phase::ClockStalled, true, true, true, false, false),
        "live source excluded");
  check(!shouldRecoverClockStall(Phase::ClockStalled, true, true, false, true, false),
        "pause wins");
  check(!shouldRecoverClockStall(Phase::StartupStalled, true, true, false, false, true),
        "seek or queued action wins");
  for (auto phase : {Phase::Unknown, Phase::Playing, Phase::Starting, Phase::Paused,
                     Phase::Buffering, Phase::LiveUnverified, Phase::Ended, Phase::Error})
    check(!shouldRecoverClockStall(phase, true, true, false, false, false),
          "non-stall does not request clock recovery");
  PlaybackHealth buffering;
  buffering.observe(0, 10, 0, Phase::Playing, 100);
  buffering.observe(100, 10, 0, Phase::Buffering, 100);
  buffering.observe(1100, 10, 0, Phase::Buffering, 100);
  auto b = buffering.read(1200, 10, 0);
  check(b.bufferingEpisodes == 1 && b.bufferingObservedMs == 1000 &&
        b.currentBufferingMs == 1000, "only sampled buffering interval counted");
  buffering.observe(1500, 10, 0, Phase::Paused, 100);
  b = buffering.read(1500, 10, 0);
  check(b.bufferingEpisodes == 1 && b.bufferingObservedMs == 1000 &&
        b.currentBufferingMs == -1, "pause closes buffering without inferring transition time");
  buffering.observe(2000, 10, 0, Phase::Buffering, 100);
  buffering.observe(2500, 10, 0, Phase::Buffering, 100);
  check(buffering.read(4501, 10, 0).bufferingObservedMs == -1, "stale totals not presented");
  buffering.observe(5500, 10, 0, Phase::Buffering, 100);
  b = buffering.read(5500, 10, 0);
  check(b.bufferingEpisodes == 3 && b.bufferingObservedMs == 1500 && b.currentBufferingMs == 0,
        "sampling gap is a new observed episode, no fabricated time");
  buffering.observe(5600, 10, 1, Phase::Buffering, 100);
  b = buffering.read(5600, 10, 1);
  check(b.bufferingEpisodes == 1 && b.bufferingObservedMs == 0, "seek resets diagnostic scope");
  buffering.observe(5700, 11, 0, Phase::Idle, 0);
  b = buffering.read(5700, 11, 0);
  check(b.bufferingEpisodes == 0 && b.bufferingObservedMs == 0 && b.currentBufferingMs == -1,
        "source epoch resets diagnostics");
  VodClock clock;
  check(clock.position(8502448) == 0 && !clock.ready(), "uninitialized clock");
  check(!clock.observe(0), "ignore decoder placeholder timestamp");
  check(clock.observe(8502448), "capture initial VOD timestamp");
  check(clock.position(8503448) == 1000 && clock.target(120000) == 8622448,
        "relative time and absolute seek");
  check(clock.position(8500000) == 0, "timestamp before origin");
  clock.observe(9000000);
  check(clock.target(0) == 8502448, "origin stable across seeks");
  clock.reset();
  check(!clock.ready() && clock.observe(62044) &&
            clock.target(120000) == 182044,
        "new decoder origin");
}
