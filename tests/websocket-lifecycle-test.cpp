#include "media-websocket.hpp"
#include <obs.h>
#include <QHash>
#include <QString>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>

static void check(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "WEBSOCKET_LIFETIME_FAIL %s\n", message);
    std::exit(1);
  }
}

struct Fixture {
  proc_handler_t *handler = nullptr;
  QHash<QString, int> registered;
  QHash<QString, int> unregistered;
  int vendors = 0;
};

int main(int argc, char **argv) {
  QTemporaryDir temporary;
  check(temporary.isValid(), "temporary directory");
  check(obs_startup("en-US", qPrintable(temporary.path()), nullptr),
        "OBS startup");
  Fixture fixture;
  fixture.handler = proc_handler_create();
  check(fixture.handler, "fixture proc handler");
  auto *global = obs_get_proc_handler();
  proc_handler_add(global, "void obs_websocket_api_get_ph(out ptr ph)",
    [](void *data, calldata_t *call) {
      auto *fixture = static_cast<Fixture *>(data);
      calldata_set_ptr(call, "ph", fixture->handler);
    }, &fixture);
  proc_handler_add(fixture.handler, "void vendor_register(string name, out ptr vendor)",
    [](void *data, calldata_t *call) {
      auto *fixture = static_cast<Fixture *>(data);
      ++fixture->vendors;
      calldata_set_ptr(call, "vendor", fixture);
    }, &fixture);
  proc_handler_add(fixture.handler,
    "void vendor_request_register(string type, ptr callback, ptr vendor, out bool success)",
    [](void *data, calldata_t *call) {
      auto *fixture = static_cast<Fixture *>(data);
      check(calldata_ptr(call, "vendor") == fixture, "registration vendor identity");
      ++fixture->registered[QString::fromUtf8(calldata_string(call, "type"))];
      calldata_set_bool(call, "success", true);
    }, &fixture);
  proc_handler_add(fixture.handler,
    "void vendor_request_unregister(string type, ptr vendor, out bool success)",
    [](void *data, calldata_t *call) {
      auto *fixture = static_cast<Fixture *>(data);
      check(calldata_ptr(call, "vendor") == fixture, "unregistration vendor identity");
      ++fixture->unregistered[QString::fromUtf8(calldata_string(call, "type"))];
      calldata_set_bool(call, "success", true);
    }, &fixture);

  registerMediaWebsocket();
  registerMediaWebsocket();
  const QStringList requests{"ListSources", "SubmitVideo", "GetRequestStatus",
                             "GetQueue", "GetPlaybackHealth", "ControlPlayback",
                             "ModifyQueue"};
  check(fixture.vendors == 1 && fixture.registered.size() == requests.size(),
        "single vendor and seven request registrations");
  for (const auto &request : requests)
    check(fixture.registered.value(request) == 1, "request registered exactly once");
  unregisterMediaWebsocket();
  unregisterMediaWebsocket();
  check(fixture.unregistered.size() == requests.size(),
        "seven request unregistrations");
  for (const auto &request : requests)
    check(fixture.unregistered.value(request) == 1,
          "request unregistered exactly once");

  proc_handler_destroy(fixture.handler);
  obs_shutdown();
  std::puts("WEBSOCKET_LIFETIME_PASS");
  return 0;
}
