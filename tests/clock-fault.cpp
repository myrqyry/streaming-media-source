// Isolated Linux smoke-test fault injection, never linked into the plugin.
#include <obs.h>
#include <atomic>
#include <dlfcn.h>
#include <cstdlib>
namespace {
std::atomic<obs_source_t *> frozen{nullptr};
std::atomic<int64_t> value{0};
std::atomic<obs_source_t *> buffering{nullptr};
using Clock = int64_t (*)(obs_source_t *);
Clock realClock() {
  static auto clock = reinterpret_cast<Clock>(dlsym(RTLD_NEXT, "obs_source_media_get_time"));
  if (!clock) std::abort();
  return clock;
}
}
extern "C" void sm_fixture_freeze_clock(obs_source_t *child) {
  if (child) value.store(realClock()(child));
  frozen.store(child);
}
extern "C" int64_t obs_source_media_get_time(obs_source_t *source) {
  return source && frozen.load() == source ? value.load() : realClock()(source);
}

extern "C" void sm_fixture_buffering(obs_source_t *child) {
  buffering.store(child);
}
extern "C" enum obs_media_state obs_source_media_get_state(obs_source_t *source) {
  using State = enum obs_media_state (*)(obs_source_t *);
  static auto real = reinterpret_cast<State>(dlsym(RTLD_NEXT, "obs_source_media_get_state"));
  if (!real) std::abort();
  return source && buffering.load() == source ? OBS_MEDIA_STATE_BUFFERING : real(source);
}
