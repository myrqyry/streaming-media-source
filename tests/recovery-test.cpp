#include "media-recovery.hpp"
#include "playback-health.hpp"
#include <cstdlib>
#include <iostream>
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
