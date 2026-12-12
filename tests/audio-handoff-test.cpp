#include "audio-handoff.hpp"
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdlib>
#include <iostream>
#include <mutex>
#include <thread>
using namespace std::chrono_literals;
void check(bool ok, const char *msg) {
  if (!ok) {
    std::cerr << msg << "\n";
    std::exit(1);
  }
}
int main() {
  std::mutex m;
  std::condition_variable cv;
  bool entered = false, release = false;
  std::atomic<int> delivered{0};
  std::atomic<float> sample{0};
  std::atomic<uint64_t> timestamp{0};
  AudioHandoff bridge([&](const AudioPacket &p) {
    std::unique_lock<std::mutex> l(m);
    if (!entered) {
      entered = true;
      cv.notify_all();
      cv.wait(l, [&] { return release; });
    }
    sample = p.planes[0][0];
    timestamp = p.timestamp;
    ++delivered;
    cv.notify_all();
  });
  float a[4] = {.25f, .5f, .75f, 1};
  const uint8_t *planes[MAX_AV_PLANES] = {reinterpret_cast<uint8_t *>(a),
                                          reinterpret_cast<uint8_t *>(a)};
  bridge.reset(1);
  check(bridge.push(planes, 4, 123, 48000, SPEAKERS_STEREO, 1),
        "first packet admitted");
  {
    std::unique_lock<std::mutex> l(m);
    check(cv.wait_for(l, 2s, [&] { return entered; }), "sink entered");
  }
  // Sink is blocked as it would be waiting for a parent OBS lock.
  auto begin = std::chrono::steady_clock::now();
  check(bridge.push(planes, 4, 456, 48000, SPEAKERS_STEREO, 1),
        "capture callback remains independent of blocked sink");
  check(std::chrono::steady_clock::now() - begin < 100ms,
        "capture does not wait on sink");
  bridge.reset(2);
  check(!bridge.push(planes, 4, 789, 48000, SPEAKERS_STEREO, 1),
        "stale generation rejected");
  check(bridge.push(planes, 4, 999, 48000, SPEAKERS_STEREO, 2),
        "new generation accepted");
  a[0] = 0;
  {
    std::lock_guard<std::mutex> l(m);
    release = true;
  }
  cv.notify_all();
  {
    std::unique_lock<std::mutex> l(m);
    check(cv.wait_for(l, 2s, [&] { return delivered == 2; }),
          "only in-flight and new packet delivered");
  }
  check(sample == .25f && timestamp == 999, "owned PCM and original timestamp");
  bridge.stop();
  check(!bridge.push(planes, 4, 1000, 48000, SPEAKERS_STEREO, 2),
        "stop rejects new capture");
  // A stalled sink must not accumulate seconds of large PCM packets.
  std::mutex backlogMutex;
  std::condition_variable backlogCv;
  bool blocked = false, unblock = false;
  std::vector<uint64_t> received;
  AudioHandoff bounded([&](const AudioPacket &p) {
    std::unique_lock<std::mutex> l(backlogMutex);
    if (!blocked) {
      blocked = true;
      backlogCv.notify_all();
      backlogCv.wait(l, [&] { return unblock; });
    }
    received.push_back(p.timestamp);
    backlogCv.notify_all();
  });
  bounded.reset(3);
  std::vector<float> pcm(4800, .5f);
  const uint8_t *large[MAX_AV_PLANES] = {
      reinterpret_cast<const uint8_t *>(pcm.data()),
      reinterpret_cast<const uint8_t *>(pcm.data())};
  check(bounded.push(large, 4800, 1, 48000, SPEAKERS_STEREO, 3),
        "initial 100ms packet");
  {
    std::unique_lock<std::mutex> l(backlogMutex);
    check(backlogCv.wait_for(l, 2s, [&] { return blocked; }),
          "backlog sink blocked");
  }
  for (uint64_t i = 2; i <= 6; ++i)
    check(bounded.push(large, 4800, i, 48000, SPEAKERS_STEREO, 3),
          "bounded backlog admits recent packet");
  auto health = bounded.health();
  check(health.queuedUs == 200000 && health.overflowDrops == 3,
        "queue health reports duration and evicted packets");
  check(!bounded.push(nullptr, 4800, 7, 48000, SPEAKERS_STEREO, 3),
        "null input rejected");
  check(!bounded.push(large, 4800, 7, 8000, SPEAKERS_STEREO, 3),
        "individual packet beyond budget rejected");
  {
    std::unique_lock<std::mutex> l(backlogMutex);
    unblock = true;
    backlogCv.notify_all();
    check(backlogCv.wait_for(
              l, 2s, [&] { return !received.empty() && received.back() == 6; }),
          "latest backlog packet delivered");
    check(received == std::vector<uint64_t>{1, 5, 6},
          "250ms queue retains only newest two 100ms packets");
  }
  check(bounded.health().queuedUs == 0, "queue duration drains");
  bounded.reset(4);
  check(bounded.health().queuedUs == 0 && bounded.health().overflowDrops == 3,
        "reset clears duration but retains lifetime overflow telemetry");
  bounded.stop();
  // Count limit independently of the playback-time budget; preserve
  // missing-channel zero-fill and the existing stop behavior.
  std::mutex countMutex;
  std::condition_variable countCv;
  bool countBlocked = false, countRelease = false;
  std::vector<uint64_t> countReceived;
  bool silent = true;
  AudioHandoff countBounded([&](const AudioPacket &p) {
    std::unique_lock<std::mutex> l(countMutex);
    if (!countBlocked) {
      countBlocked = true;
      countCv.notify_all();
      countCv.wait(l, [&] { return countRelease; });
    }
    for (float v : p.planes[1])
      silent &= v == 0.f;
    countReceived.push_back(p.timestamp);
    countCv.notify_all();
  });
  countBounded.reset(9);
  const uint8_t *mono[MAX_AV_PLANES] = {reinterpret_cast<const uint8_t *>(pcm.data())};
  check(countBounded.push(mono, 4, 0, 48000, SPEAKERS_STEREO, 9),
        "first count-bound packet");
  {
    std::unique_lock<std::mutex> l(countMutex);
    check(countCv.wait_for(l, 2s, [&] { return countBlocked; }), "count sink blocked");
  }
  for (uint64_t i = 1; i <= 20; ++i)
    check(countBounded.push(mono, 4, i, 48000, SPEAKERS_STEREO, 9), "count budget admission");
  check(countBounded.health().overflowDrops == 4 &&
        countBounded.health().queuedUs == 16 * 84, "exact count budget");
  {
    std::unique_lock<std::mutex> l(countMutex);
    countRelease = true;
    countCv.notify_all();
    check(countCv.wait_for(l, 2s, [&] { return countReceived.size() == 17; }), "count budget drains");
    check(countReceived[0] == 0 && countReceived[1] == 5 &&
          countReceived.back() == 20 && silent, "newest sixteen and silence");
  }
  countBounded.stop();
}
