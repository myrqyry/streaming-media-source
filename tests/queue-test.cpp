#include "media-queue.hpp"
#include <QCoreApplication>
#include <cstdlib>
#include <iostream>
#include <atomic>
#include <thread>
#include <limits>
void check(bool yes, const char *msg) {
  if (!yes) {
    std::cerr << msg << "\n";
    std::exit(1);
  }
}
int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  QString a = "https://youtu.be/aqz-KE-bpKQ",
          b = "https://www.youtube.com/watch?v=BaW_jenozKc",
          c = "https://youtu.be/jNQXAC9IVRw";
  MediaQueue q;
  check(q.append(a) && q.append(b) && q.append(c), "append valid videos");
  check(!q.append("https://evil.test/watch?v=x"), "reject unsupported site");
  auto saved = q.serialize();
  check(MediaQueue::fromJson(saved).items() == q.items(), "roundtrip");
  check(q.move(2, 0) && q.items().first() == c, "reorder");
  check(q.take(1) == a && q.items() == QStringList({c, b}),
        "play selected removes only selected");
  check(q.take(0) == c && q.take(0) == b && q.take(0).isEmpty(),
        "FIFO with empty boundary");
  check(MediaQueue::fromJson("[1,\"bad\"]").items().isEmpty(),
        "reject malformed entries");
  MediaQueue modes;
  modes.append(b);modes.append(c);
  auto before=modes.serialize();
  check(modes.naturalNext(a,RepeatMode::Off,false).isEmpty()&&modes.serialize()==before,"off without auto advance");
  check(modes.naturalNext(a,RepeatMode::One,false)==a&&modes.serialize()==before,"repeat one leaves queue intact");
  check(modes.naturalNext(a,RepeatMode::Queue,false).isEmpty()&&modes.serialize()==before,"repeat queue requires auto advance");
  check(modes.naturalNext(a,RepeatMode::Queue,true)==b&&modes.items()==QStringList({c,a}),"repeat rotates completed item");
  check(modes.naturalNext(b,RepeatMode::Off,true)==c&&modes.items()==QStringList({a}),"off consumes next");
  MediaQueue single;
  check(single.naturalNext(a,RepeatMode::Queue,true)==a&&single.items().isEmpty(),"repeat single-item queue");
  check(repeatMode(-1)==RepeatMode::Off&&repeatMode(3)==RepeatMode::Off,"invalid settings use off");
  MediaQueue cycle;
  for(int i=0;i<100;++i)cycle.append(b);
  check(cycle.naturalNext(a,RepeatMode::Queue,true)==b&&cycle.items().size()==100&&cycle.items().last()==a,"full queue preserves completed item");
  MediaQueue shuffled;
  shuffled.append(a);shuffled.append(b);shuffled.append(c);shuffled.append(a);
  auto expected=shuffled.items();expected.sort();
  bool reordered=false;
  auto initial=shuffled.items();
  for(int i=0;i<20;++i){shuffled.shuffle();auto actual=shuffled.items();actual.sort();check(actual==expected,"shuffle preserves exact multiset");reordered|=shuffled.items()!=initial;}
  check(reordered,"shuffle changes visible order");
  check(videoId(a) == "aqz-KE-bpKQ" && videoId(b) == "BaW_jenozKc",
        "video IDs");
  check(videoId("https://youtube.com.evil.test/watch?v=BaW_jenozKc").isEmpty(),
        "host spoof");
  check(videoId("https://www.youtube.com/shorts/jNQXAC9IVRw") == "jNQXAC9IVRw",
        "shorts");
  check(reachedVodEnd(634000, 634566, false), "known natural VOD end");
  check(!reachedVodEnd(45000, 634566, false), "early disconnect is not end");
  check(!reachedVodEnd(0, 0, false), "unknown duration is not completion");
  check(!reachedVodEnd(634000, 634566, true),
        "live stream is not completed VOD");
  check(!reachedVodEnd(0, 2000, false),
        "short video not completed before progress");
  MediaQueue requests;
  check(requests.appendRequest(a, {}, false) == "disabled", "opt-in required");
  check(requests.appendRequest("https://evil.test/watch?v=x", {}, true) ==
            "invalid_url",
        "reject remote URL");
  check(requests.appendRequest(a, b, true) == "queued", "valid request");
  check(requests.items().first() ==
            "https://www.youtube.com/watch?v=aqz-KE-bpKQ",
        "canonical URL");
  check(
      requests.appendRequest("https://www.youtube.com/watch?v=aqz-KE-bpKQ&t=4",
                             {}, true) == "duplicate",
      "reject equivalent duplicate");
  check(requests.appendRequest(b, b, true) == "duplicate",
        "reject current video");
  check(requests.appendRequest(c, {}, true) == "queued",
        "second valid request");
  MediaQueue full;
  for (int i = 0; i < 100; i++)
    full.append(a);
  check(full.appendRequest(c, {}, true) == "queue_full", "bounded queue");
  // A queue must never serialize beyond the size its own loader accepts.
  const QString longUrl=a+"?context="+QString(1900,'x');
  MediaQueue large;
  int accepted=0;
  for(int i=0;i<100;++i)if(large.append(longUrl))++accepted;
  check(accepted>0&&accepted<100,"serialized capacity enforced before append");
  check(large.serialize().size()<=100000&&MediaQueue::fromJson(large.serialize()).items()==large.items(),"large queue round trips without loss");
  const auto largeBefore=large.serialize();
  check(!large.append(longUrl)&&large.serialize()==largeBefore,"rejected append preserves existing queue");
  MediaQueue twitch;
  auto clip = QString("https://clips.twitch.tv/ExampleClip-123");
  check(twitch.append("https://www.twitch.tv/LofiGirl"),
        "Twitch channel queue");
  check(twitch.appendRequest(clip, {}, true) == "queued",
        "Twitch clip request");
  check(twitch.appendRequest(
            "https://twitch.tv/user/clip/ExampleClip-123?foo=bar", {}, true) ==
            "duplicate",
        "canonical clip alias");
  check(twitch.appendRequest("https://twitch.tv/lofigirl", {}, true) ==
            "duplicate",
        "channel case identity");
  check(MediaQueue::fromJson(twitch.serialize()).items() == twitch.items(),
        "mixed provider persistence");
  check(twitch.appendRequest("https://m.twitch.tv/videos/123?t=2h", {}, true) ==
            "queued",
        "VOD queue request");
  check(twitch.appendRequest("https://www.twitch.tv/videos/123", {}, true) ==
            "duplicate",
        "VOD canonical duplicate");
  check(twitch.items().last() == "https://www.twitch.tv/videos/123",
        "canonical VOD persistence");
  check(MediaQueue::fromJson(twitch.serialize()).items() == twitch.items(),
        "mixed VOD queue roundtrip");
  check(twitch.appendRequest("https://www.kick.com/XQC", {}, true) == "queued",
        "Kick queue");
  check(twitch.appendRequest("https://kick.com/xqc", {}, true) == "duplicate",
        "Kick alias");
  check(MediaQueue::fromJson(twitch.serialize()).items() == twitch.items(),
        "three provider roundtrip");
  check(kickClipDuration(32000, 30000) == 30000, "Kick clip bounded padding");
  check(kickClipDuration(32000, 10000) == 32000,
        "reject large duration mismatch");
  check(kickClipDuration(32000, -1) == 32000, "missing clip duration");
  check(reachedVodEnd(29973, kickClipDuration(32000, 30000), false),
        "observed clip EOF");
  check(!reachedVodEnd(15000, kickClipDuration(32000, 30000), false),
        "early clip interruption");
  VodProgress progress;
  progress.observe(626590);
  progress.observe(633000);
  progress.observe(23);
  check(reachedVodEnd(progress.position(), 634566, false),
        "decoder clock reset preserves observed end");
  progress.seek(45000);
  progress.observe(633000);
  check(progress.position() == 0,
        "ignore old decoder position after backward seek");
  progress.observe(45030);
  progress.observe(46000);
  check(!reachedVodEnd(progress.position(), 634566, false),
        "backward seek does not advance queue");
  progress.reset();
  check(progress.position() == 0, "new playback clears progress");
  progress.seek(std::numeric_limits<qint64>::max());
  progress.observe(std::numeric_limits<qint64>::max()-1);
  check(progress.position()==std::numeric_limits<qint64>::max()-1,
        "seek confirmation near clock limit");
  std::atomic<bool> start{false},valid{true};
  auto wait=[&]{while(!start.load(std::memory_order_acquire))std::this_thread::yield();};
  std::thread seeker([&]{wait();for(int i=0;i<100000;++i){progress.seek(i%2?45000:0);if(i%17==0)progress.reset();}});
  std::thread decoder([&]{wait();for(int i=0;i<100000;++i)progress.observe(i%64000);});
  std::thread reader([&]{wait();for(int i=0;i<100000;++i){auto pos=progress.position();if(pos<0)valid=false;}});
  start.store(true,std::memory_order_release);
  seeker.join();decoder.join();reader.join();
  check(valid,"concurrent progress never negative");
  progress.seek(45000);progress.observe(633000);
  check(progress.position()==0,"old timestamp still rejected after concurrent activity");
  progress.observe(45000);check(progress.position()==45000,"seek confirmation after concurrent activity");

}
