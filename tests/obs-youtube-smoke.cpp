#include "media-dock.hpp"
#include "media-queue.hpp"
#include "resume-bookmark.hpp"
#include <QApplication>
#include <QAction>
#include <QComboBox>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QProcess>
#include <QPushButton>
#include <QTemporaryDir>
#include <QToolButton>
#include <QWidget>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <dlfcn.h>
#include <memory>
#include <mutex>
#include <obs-module.h>
#include <obs.h>
#include <thread>
#include <iostream>
#include <utility>
#include <vector>
using namespace std::chrono_literals;
std::atomic<int> frames{0}, audio{0}, mixed{0}, changedFrames{0}, allChanges{0};
uint64_t previousOutput = 0;
uint64_t previousFrame = 0;
std::mutex uiMutex;
std::vector<std::pair<obs_task_t, void *>> tasks;
void queueUi(obs_task_t f, void *p, bool wait) {
  if (wait) {
    f(p);
    return;
  }
  std::lock_guard<std::mutex> l(uiMutex);
  tasks.emplace_back(f, p);
}
void pump() {
  std::vector<std::pair<obs_task_t, void *>> t;
  {
    std::lock_guard<std::mutex> l(uiMutex);
    t.swap(tasks);
  }
  for (auto &p : t)
    p.first(p.second);
  QCoreApplication::processEvents();
}
void videoCb(void *, struct video_data *v) {
  if (!v->data[0])
    return;
  int different = 0;
  for (int y = 0; y < 180; y += 8)
    for (int x = 0; x < 320; x += 8)
      if (v->data[0][y * v->linesize[0] + x] > 30)
        different++;
  {
    uint64_t hash = 1469598103934665603ULL;
    for (int y = 0; y < 180; y += 4)
      for (int x = 0; x < 320; x += 4)
        hash = (hash ^ v->data[0][y * v->linesize[0] + x]) * 1099511628211ULL;
    if (hash != previousOutput) {
      previousOutput = hash;
      ++allChanges;
    }
    if (different > 30) {
      ++frames;
      if (hash != previousFrame) {
        previousFrame = hash;
        ++changedFrames;
      }
    }
  }
}
void audioCb(void *, obs_source_t *, const struct audio_data *a, bool muted) {
  if (muted || !a->data[0])
    return;
  auto p = (float *)a->data[0];
  for (uint32_t i = 0; i < a->frames; i++)
    if (std::abs(p[i]) > 0.001f) {
      audio++;
      break;
    }
}
void mixedCb(void *, size_t, struct audio_data *a) {
  if (!a->data[0])
    return;
  auto p = (float *)a->data[0];
  for (uint32_t i = 0; i < a->frames; i++)
    if (std::abs(p[i]) > 0.001f) {
      mixed++;
      break;
    }
}
bool load(const char *path, const char *data) {
  obs_module_t *m = nullptr;
  return obs_open_module(&m, path, data) == MODULE_SUCCESS &&
         obs_init_module(m);
}
template <class F> bool until(int secs, F f) {
  auto end = std::chrono::steady_clock::now() + std::chrono::seconds(secs);
  do {
    pump();
    if (f())
      return true;
    std::this_thread::sleep_for(100ms);
  } while (std::chrono::steady_clock::now() < end);
  return false;
}
static void queueCommand(obs_source_t *s, const char *op, const char *url = "",
                         int row = -1, int target = -1) {
  calldata_t c;
  calldata_init(&c);
  calldata_set_string(&c, "op", op);
  calldata_set_string(&c, "url", url);
  calldata_set_int(&c, "row", row);
  calldata_set_int(&c, "target", target);
  proc_handler_call(obs_source_get_proc_handler(s), "streaming_media_command",
                    &c);
  calldata_free(&c);
}
static QStringList queued(obs_source_t *s) {
  auto d = obs_source_get_settings(s);
  auto a = QJsonDocument::fromJson(QByteArray(obs_data_get_string(d, "queue")))
               .array();
  obs_data_release(d);
  QStringList result;
  for (auto v : a)
    result.append(v.toString());
  return result;
}
static QString currentUrl(obs_source_t *s) {
  auto d = obs_source_get_settings(s);
  auto r = QString::fromUtf8(obs_data_get_string(d, "url"));
  obs_data_release(d);
  return r;
}
int main(int argc, char **argv) {
  QApplication app(argc, argv);
  QTemporaryDir tmp;
  if (argc != 3)
    return 2;
  if (!obs_startup(
          "en-US",
          qPrintable(qEnvironmentVariable("SMOKE_MODULE_CONFIG", tmp.path())),
          nullptr))
    return 2;
  obs_set_ui_task_handler(queueUi);
  obs_audio_info ai{48000, SPEAKERS_STEREO};
  if (!obs_reset_audio(&ai))
    return 2;
  obs_video_info v{};
  v.graphics_module = "libobs-opengl";
  v.fps_num = 30;
  v.fps_den = 1;
  v.base_width = 1920;
  v.base_height = 1080;
  v.output_width = 320;
  v.output_height = 180;
  v.output_format = VIDEO_FORMAT_I420;
  v.colorspace = VIDEO_CS_709;
  v.range = VIDEO_RANGE_PARTIAL;
  v.scale_type = OBS_SCALE_BILINEAR;
  if (obs_reset_video(&v) != OBS_VIDEO_SUCCESS)
    return 2;
  if (!load("/usr/lib/x86_64-linux-gnu/obs-plugins/obs-ffmpeg.so",
            "/usr/share/obs/obs-plugins/obs-ffmpeg") ||
      !load(argv[1],
            qPrintable(qEnvironmentVariable("SMOKE_MODULE_DATA", tmp.path()))))
    return 2;
  if (qEnvironmentVariableIntValue("SMOKE_DOCK_CREATE")) {
    auto *scene = obs_scene_create("Dock smoke scene");
    if (!scene)
      return 2;
    std::unique_ptr<QWidget> dock(createMediaDockWidget({}, {}, [scene] {
      return obs_source_get_ref(obs_scene_get_source(scene));
    }, [] { return false; }));
    dock->show();
    auto *picker = dock->findChild<QComboBox *>("media-source-picker");
    auto *video = dock->findChild<QAction *>("media-add-video-source");
    auto *audio = dock->findChild<QAction *>("media-add-audio-source");
    auto checkSource = [&](const char *name, const char *type) {
      auto *item = obs_scene_find_source(scene, name);
      if (!item || !picker)
        return false;
      auto *source = obs_sceneitem_get_source(item);
      auto *settings = obs_source_get_settings(source);
      const bool empty = !*obs_data_get_string(settings, "url");
      obs_data_release(settings);
      calldata_t call;
      calldata_init(&call);
      const bool ready = proc_handler_call(obs_source_get_proc_handler(source),
                                          "streaming_media_status", &call);
      calldata_free(&call);
      return ready && empty && QString::fromUtf8(obs_source_get_unversioned_id(source)) == type &&
             picker->currentData().toString() == QString::fromUtf8(obs_source_get_uuid(source));
    };
    const bool empty = picker && picker->count() == 0;
    if (video)
      video->trigger();
    const bool addedVideo = picker && picker->count() == 1 &&
                            checkSource("Streaming Media", "streaming_media_youtube");
    if (audio)
      audio->trigger();
    const bool addedAudio = picker && picker->count() == 2 &&
                            checkSource("Streaming Audio", "streaming_media_audio");
    dock.reset();
    for (const auto *name : {"Streaming Media", "Streaming Audio"})
      if (auto *item = obs_scene_find_source(scene, name))
        obs_sceneitem_remove(item);
    obs_scene_release(scene);
    pump();
    obs_wait_for_destroy_queue();
    pump();
    obs_shutdown();
    std::cout << "DOCK_CREATE empty=" << empty << " video=" << addedVideo
              << " audio=" << addedAudio << std::endl;
    return empty && addedVideo && addedAudio ? 0 : 1;
  }
  const auto chromaModule=qEnvironmentVariable("SMOKE_CHROMA_MODULE");
  if(!chromaModule.isEmpty()&&!load(qPrintable(chromaModule),qPrintable(tmp.path())))return 2;
  auto d = obs_data_create();
  obs_data_set_string(d, "url", argv[2]);
  obs_data_set_bool(d,"decoder_chroma",!chromaModule.isEmpty());
  const auto maxHeight = qEnvironmentVariableIntValue("SMOKE_MAX_HEIGHT");
  if (maxHeight >= 144 && maxHeight <= 2160)
    obs_data_set_int(d, "height", maxHeight);
  obs_data_set_bool(d, "hw", qEnvironmentVariableIntValue("SMOKE_HW") != 0);
  if (qEnvironmentVariableIntValue("SMOKE_NO_RECOVERY"))
    obs_data_set_bool(d, "auto_recover", false);
  const bool audioMode = qEnvironmentVariableIntValue("SMOKE_AUDIO") != 0;
  const auto restartMode = qEnvironmentVariable("SMOKE_RESTART_MODE");
  const auto restartFile = qEnvironmentVariable("SMOKE_RESTART_FILE");
  obs_source_t *s = nullptr;
  if (restartMode.startsWith("restore") || restartMode == "stopped") {
    auto saved = obs_data_create_from_json_file(qPrintable(restartFile));
    if (saved) {
      s = obs_load_source(saved);
      obs_data_release(saved);
      if (s)
        obs_source_load(s);
    }
  } else
    s = obs_source_create(audioMode ? "streaming_media_audio"
                                    : "streaming_media_youtube",
                          "Media smoke", d, nullptr);
  obs_data_release(d);
  if (!s)
    return 2;
  if (qEnvironmentVariableIntValue("SMOKE_AUDIO_HEALTH")) {
    calldata_t c;
    calldata_init(&c);
    const bool registered = proc_handler_call(
        obs_source_get_proc_handler(s), "streaming_media_audio_health_v1", &c);
    const bool idle = calldata_int(&c, "queuedUs") == 0 &&
                      calldata_int(&c, "overflowDrops") == 0;
    calldata_free(&c);
    std::unique_ptr<QWidget> dock(createMediaDockWidget());
    dock->show();
    auto *status = dock->findChild<QLabel *>("media-status");
    const bool visible = until(3, [&] {
      return status &&
             status->toolTip().contains("Queued audio: 0.0 ms / 250 ms") &&
             status->toolTip().contains(
                 "Overflow packets dropped (source lifetime): 0");
    });
    std::cout << "AUDIO_HEALTH registered=" << registered << " idle=" << idle
              << " tooltip=" << visible << std::endl;
    dock.reset();
    obs_source_release(s);
    pump();
    obs_shutdown();
    return registered && idle && visible ? 0 : 1;
  }
  if (qEnvironmentVariableIntValue("SMOKE_ACTIONS")) {
    auto *proc = obs_source_get_proc_handler(s);
    calldata_t c;
    calldata_init(&c);
    bool discovered = proc_handler_call(proc, "mqr_source_actions_v1", &c);
    auto actions = QJsonDocument::fromJson(
        QByteArray(calldata_string(&c, "json"))).array();
    calldata_free(&c);
    auto invoke = [&](const char *id) {
      calldata_t call;
      calldata_init(&call);
      calldata_set_string(&call, "id", id);
      const bool called = proc_handler_call(proc, "mqr_source_action_v1", &call);
      const bool accepted = called && calldata_bool(&call, "accepted");
      calldata_free(&call);
      return accepted;
    };
    const bool invalid = !invoke("unknown-action");
    const bool on = invoke("auto-advance-on") && until(3, [&] {
      auto *settings = obs_source_get_settings(s);
      bool value = obs_data_get_bool(settings, "auto_advance");
      obs_data_release(settings);
      return value;
    });
    const bool off = invoke("auto-advance-off") && until(3, [&] {
      auto *settings = obs_source_get_settings(s);
      bool value = obs_data_get_bool(settings, "auto_advance");
      obs_data_release(settings);
      return !value;
    });
    std::cout << "ACTIONS discovered=" << discovered << " count=" << actions.size()
              << " invalid=" << invalid << " on=" << on << " off=" << off << std::endl;
    obs_source_release(s);
    pump();
    obs_shutdown();
    return discovered && actions.size() == 3 && invalid && on && off ? 0 : 1;
  }
  auto scene = obs_scene_create("Smoke scene");
  auto item = obs_scene_add(scene, s);
  obs_set_output_source(0, obs_scene_get_source(scene));
  obs_source_add_audio_capture_callback(s, audioCb, nullptr);
  obs_add_raw_video_callback(nullptr, videoCb, nullptr);
  audio_convert_info conv{48000, AUDIO_FORMAT_FLOAT_PLANAR, SPEAKERS_STEREO};
  obs_add_raw_audio_callback(0, &conv, mixedCb, nullptr);
  const bool clockFault = qEnvironmentVariableIntValue("SMOKE_CLOCK_FAULT") != 0;
  const bool bufferFault = qEnvironmentVariableIntValue("SMOKE_BUFFER_FAULT") != 0;
  if (clockFault || bufferFault || qEnvironmentVariableIntValue("SMOKE_PLAYBACK_HEALTH")) {
    auto phaseIs = [&](const char *expected) {
      calldata_t c;
      calldata_init(&c);
      const bool called = proc_handler_call(obs_source_get_proc_handler(s),
          "streaming_media_playback_health_v1", &c);
      const auto age = calldata_int(&c, "sampleAgeMs");
      const bool matches = called &&
          QString::fromUtf8(calldata_string(&c, "phase")) == expected &&
          age >= 0 && age <= 2000;
      calldata_free(&c);
      return matches;
    };
    std::unique_ptr<QWidget> dock(createMediaDockWidget());
    dock->show();
    auto *status = dock->findChild<QLabel *>("media-status");
    const bool playing = until(45, [&] {
      return phaseIs("playing") && mixed > 15 && frames > 15;
    });
    const bool tooltip = until(3, [&] {
      return status && status->toolTip().contains("Playback health: playing");
    });
    bool faultPass = true;
    bool bufferPass = true;
    if (bufferFault) {
      using ForceBuffer = void (*)(obs_source_t *);
      auto force = reinterpret_cast<ForceBuffer>(dlsym(RTLD_DEFAULT, "sm_fixture_buffering"));
      obs_source_t *child = nullptr;
      obs_source_enum_active_sources(s, [](obs_source_t *, obs_source_t *c, void *p) {
        auto out = static_cast<obs_source_t **>(p);
        if (!*out) *out = obs_source_get_ref(c);
      }, &child);
      auto read = [&](bool active) {
        calldata_t c;
        calldata_init(&c);
        const bool called = proc_handler_call(obs_source_get_proc_handler(s),
            "streaming_media_buffering_health_v1", &c);
        const auto episodes = calldata_int(&c, "episodes");
        const auto observed = calldata_int(&c, "observedMs");
        const auto current = calldata_int(&c, "currentMs");
        const bool good = called && episodes >= 1 && observed >= 500 &&
            (active ? current >= 500 : current == -1);
        calldata_free(&c);
        return good;
      };
      const bool ready = playing && force && child;
      bool observed = false, visible = false, cleared = false;
      if (ready) {
        force(child);
        observed = until(5, [&] { return phaseIs("buffering") && read(true); });
        visible = until(3, [&] { return status && status->text().contains("s observed") &&
            status->toolTip().contains("Observed decoder buffering:"); });
        force(nullptr);
        cleared = until(5, [&] { return phaseIs("playing") && read(false); });
      }
      if (force) force(nullptr);
      if (child) obs_source_release(child);
      bufferPass = ready && observed && visible && cleared;
      fprintf(stderr, "BUFFER_FAULT ready=%d observed=%d visible=%d cleared=%d\n",
          ready, observed, visible, cleared);
    }
    if (clockFault) {
      using Freeze = void (*)(obs_source_t *);
      auto freeze = reinterpret_cast<Freeze>(dlsym(RTLD_DEFAULT, "sm_fixture_freeze_clock"));
      obs_source_t *child = nullptr;
      obs_source_enum_active_sources(s, [](obs_source_t *, obs_source_t *c, void *p) {
        auto out = static_cast<obs_source_t **>(p);
        if (!*out) *out = obs_source_get_ref(c);
      }, &child);
      const bool ready = playing && freeze && child &&
          until(8, [&] { return obs_source_media_get_time(s) > 2000; });
      bool diagnosed=false, noRetry=false, recovering=false, recovered=false;
      if (ready) {
        freeze(child);
        const auto position = obs_source_media_get_time(s);
        diagnosed = until(9, [&] { return phaseIs("clock_stalled"); });
        noRetry = diagnosed && obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING;
        auto *patch = obs_data_create();
        obs_data_set_bool(patch, "recover_clock_stalls", true);
        obs_source_update(s, patch);
        obs_data_release(patch);
        recovering = until(4, [&] { return phaseIs("recovering"); });
        freeze(nullptr);
        const auto before = mixed.load();
        recovered = recovering && until(55, [&] {
          return phaseIs("playing") && mixed > before + 15 &&
              std::abs(obs_source_media_get_time(s) - position) < 5000;
        });
      }
      if (freeze) freeze(nullptr);
      if (child) obs_source_release(child);
      faultPass = ready && diagnosed && noRetry && recovering && recovered;
      fprintf(stderr, "CLOCK_FAULT ready=%d diagnosed=%d default_no_retry=%d recovering=%d recovered=%d\n",
          ready, diagnosed, noRetry, recovering, recovered);
    }
    obs_source_media_play_pause(s, true);
    const bool paused = until(5, [&] {
      return phaseIs("paused") &&
          obs_source_media_get_state(s) == OBS_MEDIA_STATE_PAUSED;
    });
    // Wait beyond the clock-stall threshold while intentionally paused.
    const bool stillPaused = until(7, [&] {
      static auto since = std::chrono::steady_clock::now();
      return std::chrono::steady_clock::now() - since >= 6s && phaseIs("paused");
    });
    obs_source_media_play_pause(s, false);
    const bool resumed = until(10, [&] { return phaseIs("playing"); });
    obs_source_media_stop(s);
    const bool idle = until(5, [&] { return phaseIs("idle"); });
    fprintf(stderr, "PLAYBACK_HEALTH playing=%d tooltip=%d paused=%d stable=%d resumed=%d idle=%d\n",
        playing, tooltip, paused, stillPaused, resumed, idle);
    dock.reset();
    obs_remove_raw_video_callback(videoCb, nullptr);
    obs_remove_raw_audio_callback(0, mixedCb, nullptr);
    obs_source_remove_audio_capture_callback(s, audioCb, nullptr);
    obs_set_output_source(0, nullptr);
    obs_sceneitem_remove(item);
    obs_scene_release(scene);
    obs_source_release(s);
    obs_wait_for_destroy_queue();
    pump();
    obs_shutdown();
    return playing && tooltip && paused && stillPaused && resumed && idle && faultPass && bufferPass ? 0 : 1;
  }
  if (!restartMode.isEmpty()) {
    const auto savedPosition = [&] {
      auto *settings = obs_source_get_private_settings(s);
      auto saved = decodeResume(
          QString::fromUtf8(obs_data_get_string(settings, "resume_bookmark")),
          QString::fromUtf8(obs_source_get_uuid(s)), currentUrl(s));
      obs_data_release(settings);
      return saved;
    };
    bool ok = false;
    if (restartMode.startsWith("record")) {
      const bool shouldPause = restartMode == "record";
      const bool ready = until(60, [&] {
        return obs_source_media_get_time(s) > 3000 && mixed > 15 &&
               (audioMode || changedFrames > 5);
      });
      queueCommand(s, "append", "https://www.youtube.com/watch?v=jNQXAC9IVRw");
      const bool queueOk = until(3, [&] { return queued(s).size() == 1; });
      if (shouldPause)
        obs_source_media_play_pause(s, true);
      const bool paused = until(5, [&] {
        return obs_source_media_get_state(s) ==
               (shouldPause ? OBS_MEDIA_STATE_PAUSED : OBS_MEDIA_STATE_PLAYING);
      });
      const auto position = obs_source_media_get_time(s);
      auto saved = obs_save_source(s);
      auto bookmark = savedPosition();
      const bool wrote = obs_data_save_json_safe(saved, qPrintable(restartFile),
                                                 "tmp", nullptr);
      obs_data_release(saved);
      ok = ready && queueOk && paused && wrote && bookmark &&
           bookmark->mode ==
               (shouldPause ? ResumeMode::Paused : ResumeMode::Playing) &&
           position > 2000 && std::abs(position - bookmark->position) < 1000;
      fprintf(stderr,
              "RESTART_RECORD ready=%d queue=%d paused=%d saved=%d pos=%lld "
              "bookmark=%lld ok=%d\n",
              ready, queueOk, paused, wrote, (long long)position,
              (long long)(bookmark ? bookmark->position : -1), ok);
    } else if (restartMode == "restore-playing") {
      const auto bookmark = savedPosition();
      const auto expected = bookmark ? bookmark->position : -1;
      const bool playing = until(70, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
               obs_source_media_get_time(s) >= expected - 1000 && mixed > 10 &&
               (audioMode || changedFrames > 5);
      });
      const auto position = obs_source_media_get_time(s);
      ok = bookmark && bookmark->mode == ResumeMode::Playing && playing &&
           std::abs(position - expected) < 6000 && queued(s).size() == 1;
      fprintf(stderr,
              "RESTART_PLAYING expected=%lld pos=%lld playback=%d queue=%lld "
              "ok=%d\n",
              (long long)expected, (long long)position, playing,
              (long long)queued(s).size(), ok);
    } else if (restartMode == "restore") {
      const auto bookmark = savedPosition();
      const auto expected = bookmark ? bookmark->position : -1;
      const bool paused = until(70, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PAUSED;
      });
      const auto position = obs_source_media_get_time(s);
      const bool queueOk =
          queued(s) ==
          QStringList{"https://www.youtube.com/watch?v=jNQXAC9IVRw"};
      std::this_thread::sleep_for(600ms);
      const auto later = obs_source_media_get_time(s);
      const bool stable = std::abs(later - position) < 500;
      auto before = mixed.load(), video = changedFrames.load();
      obs_source_media_play_pause(s, false);
      const bool resumed = until(12, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
               obs_source_media_get_time(s) > position + 500 &&
               mixed > before + 10 && (audioMode || changedFrames > video + 5);
      });
      obs_source_media_stop(s);
      const bool stopped = until(5, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
      });
      auto saved = obs_save_source(s);
      const bool wrote = obs_data_save_json_safe(saved, qPrintable(restartFile),
                                                 "tmp", nullptr);
      obs_data_release(saved);
      auto stopBookmark = savedPosition();
      ok = bookmark && paused && stable && position > 1000 &&
           std::abs(position - expected) < 3000 && queueOk && resumed &&
           stopped && wrote && stopBookmark &&
           stopBookmark->mode == ResumeMode::Stopped;
      fprintf(stderr,
              "RESTART_RESTORE expected=%lld pos=%lld later=%lld paused=%d "
              "stable=%d queue=%d resumed=%d stopped=%d saved=%d ok=%d\n",
              (long long)expected, (long long)position, (long long)later,
              paused, stable, queueOk, resumed, stopped, wrote, ok);
    } else if (restartMode == "stopped") {
      for (int i = 0; i < 25; ++i) {
        pump();
        std::this_thread::sleep_for(100ms);
      }
      auto bookmark = savedPosition();
      ok = bookmark && bookmark->mode == ResumeMode::Stopped &&
           obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED &&
           mixed == 0 && queued(s).size() == 1;
      fprintf(stderr, "RESTART_STOPPED state=%d audio=%d queue=%lld ok=%d\n",
              obs_source_media_get_state(s), mixed.load(),
              (long long)queued(s).size(), ok);
    }
    obs_remove_raw_video_callback(videoCb, nullptr);
    obs_remove_raw_audio_callback(0, mixedCb, nullptr);
    obs_source_remove_audio_capture_callback(s, audioCb, nullptr);
    obs_set_output_source(0, nullptr);
    obs_sceneitem_remove(item);
    obs_scene_release(scene);
    obs_source_release(s);
    obs_wait_for_destroy_queue();
    pump();
    obs_shutdown();
    return ok ? 0 : 1;
  }
  const auto expectedError = qEnvironmentVariable("SMOKE_EXPECT_ERROR");
  if (!expectedError.isEmpty()) {
    bool failed = until(15, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_ERROR;
    });
    calldata_t c;
    calldata_init(&c);
    proc_handler_call(obs_source_get_proc_handler(s), "streaming_media_status", &c);
    const auto error = QString::fromUtf8(calldata_string(&c, "error"));
    calldata_free(&c);
    bool safe = error == expectedError && !error.contains("PRIVATE_FIXTURE");
    fprintf(stderr, "EXTRACTOR_FAILURE terminal=%d diagnostic=%d\n", failed, safe);
    obs_source_media_stop(s);
    pump();
    obs_remove_raw_video_callback(videoCb, nullptr);
    obs_remove_raw_audio_callback(0, mixedCb, nullptr);
    obs_source_remove_audio_capture_callback(s, audioCb, nullptr);
    obs_set_output_source(0, nullptr);
    obs_sceneitem_remove(item);
    obs_scene_release(scene);
    obs_source_release(s);
    for (int i = 0; i < 20; ++i) { pump(); std::this_thread::sleep_for(20ms); }
    obs_wait_for_destroy_queue();
    pump();
    obs_shutdown();
    return failed && safe ? 0 : 1;
  }
  // Exercise the previously inverted parent/child filter lock order while
  // actual decoder audio is arriving. Keep one source ref until the probe
  // joins.
  std::atomic<bool> queryDone{false};
  std::atomic<unsigned> dimensionQueries{0};
  std::thread dimensions([&] {
    while (!queryDone) {
      (void)obs_source_get_width(s);
      (void)obs_source_get_height(s);
      ++dimensionQueries;
      std::this_thread::sleep_for(1ms);
    }
  });
  bool playing = until(45, [&] {
    return audio > 15 && mixed > 15 &&
           (audioMode ? obs_source_get_width(s) == 0 && frames == 0
                      : frames > 15 && obs_source_get_width(s) > 0) &&
           obs_source_media_get_time(s) > 1000;
  });
  fprintf(stderr,
          "PLAY width=%u height=%u nonblack=%d source_audio=%d mixed_audio=%d "
          "state=%d time=%lld duration=%lld\n",
          obs_source_get_width(s), obs_source_get_height(s), frames.load(),
          audio.load(), mixed.load(), obs_source_media_get_state(s),
          (long long)obs_source_media_get_time(s),
          (long long)obs_source_media_get_duration(s));
  if(!chromaModule.isEmpty()){
    auto count=[&](){
      calldata_t c;calldata_init(&c);
      const bool ok=proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_chroma_v1",&c);
      const bool selected=ok&&calldata_bool(&c,"requested")&&calldata_bool(&c,"available")&&calldata_bool(&c,"selected");
      const auto frames=calldata_int(&c,"frames");calldata_free(&c);return selected?frames:-1;
    };
    const auto before=count();
    const bool reconstructed=playing&&before>0&&until(3,[&]{return count()>before;});
    fprintf(stderr,"CHROMA_PLAY selected=%d frames=%lld advancing=%d\n",before>=0,(long long)before,reconstructed);
    queryDone=true;dimensions.join();
    obs_source_media_stop(s);pump();
    obs_remove_raw_video_callback(videoCb,nullptr);obs_remove_raw_audio_callback(0,mixedCb,nullptr);
    obs_source_remove_audio_capture_callback(s,audioCb,nullptr);
    obs_set_output_source(0,nullptr);obs_sceneitem_remove(item);obs_scene_release(scene);
    obs_source_release(s);obs_wait_for_destroy_queue();pump();obs_shutdown();
    return reconstructed?0:1;
  }
  if (qEnvironmentVariableIntValue("SMOKE_SEEK_ACTIVITY_ONLY")) {
    auto activity=[&](){
      calldata_t c;calldata_init(&c);
      const bool ok=proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_seek_activity_v1",&c);
      const bool active=calldata_bool(&c,"active");calldata_free(&c);
      return ok?int(active):-1;
    };
    const auto hsModule=qEnvironmentVariable("SMOKE_SEEK_HYPERSHADER_MODULE");
    const bool withFilter=!hsModule.isEmpty();
    obs_source_t *restoration=nullptr;
    bool filterReady=!withFilter,filterActive=!withFilter,filterClear=!withFilter;
    auto filterHint=[&](){
      if(!restoration)return -1;
      calldata_t c;calldata_init(&c);
      const bool ok=proc_handler_call(obs_source_get_proc_handler(restoration),"hypershader_restoration_seek_v1",&c);
      const int hint=ok&&calldata_bool(&c,"available")?int(calldata_bool(&c,"active")):-1;
      calldata_free(&c);return hint;
    };
    if(withFilter&&playing&&load(qPrintable(hsModule),qPrintable(qEnvironmentVariable("SMOKE_SEEK_HYPERSHADER_DATA")))){
      auto *cfg=obs_data_create();
      obs_data_set_string(cfg,"shader_file","shaders/root/stream-restoration/filter.adaptive_restoration.effect");
      obs_data_set_int(cfg,"preset",-1);obs_data_set_int(cfg,"preset_schema",2);
      obs_data_set_int(cfg,"param_quality",0);obs_data_set_double(cfg,"param_suspend_on_seek",1);
      restoration=obs_source_create_private("hypershader_filter","Seek restoration probe",cfg);
      obs_data_release(cfg);
      if(restoration){
        obs_source_filter_add(s,restoration);
        filterReady=until(6,[&]{return filterHint()==0;});
      }
    }
    bool idle=activity()==0,admitted=false,settled=false,cleared=false;
    const auto duration=obs_source_media_get_duration(s);
    if(playing&&duration>15000){
      const auto target=std::min<int64_t>(duration-5000,obs_source_media_get_time(s)+10000);
      obs_source_media_set_time(s,target);
      admitted=until(2,[&]{return activity()==1;});
      if(withFilter&&filterReady)filterActive=until(2,[&]{return filterHint()==1;});
      settled=until(18,[&]{return std::abs(obs_source_media_get_time(s)-target)<2500&&activity()==0;});
      if(withFilter&&filterActive)filterClear=until(3,[&]{return filterHint()==0;});
      obs_source_media_stop(s);pump();cleared=until(2,[&]{return activity()==0&&obs_source_media_get_state(s)==OBS_MEDIA_STATE_STOPPED;});
    }
    fprintf(stderr,"SEEK_ACTIVITY playing=%d idle=%d admitted=%d settled=%d stop=%d\n",playing,idle,admitted,settled,cleared);
    if(withFilter)fprintf(stderr,"SEEK_INTEROP ready=%d active=%d cleared=%d\n",filterReady,filterActive,filterClear);
    if(restoration){obs_source_filter_remove(s,restoration);obs_source_release(restoration);}
    queryDone=true;dimensions.join();
    obs_source_media_stop(s);pump();
    obs_remove_raw_video_callback(videoCb,nullptr);obs_remove_raw_audio_callback(0,mixedCb,nullptr);
    obs_source_remove_audio_capture_callback(s,audioCb,nullptr);
    obs_set_output_source(0,nullptr);obs_sceneitem_remove(item);obs_scene_release(scene);
    obs_source_release(s);obs_wait_for_destroy_queue();pump();obs_shutdown();
    return playing&&idle&&admitted&&settled&&cleared&&filterReady&&filterActive&&filterClear?0:1;
  }
  // A small provider-independent receipt checks real playback and the
  // selected rendition metadata without unrelated queue/thumbnail fixtures.
  if (qEnvironmentVariableIntValue("SMOKE_RENDITION_ONLY")) {
    calldata_t c;calldata_init(&c);
    const bool read = proc_handler_call(obs_source_get_proc_handler(s),
                                       "streaming_media_info", &c);
    const auto info = QJsonDocument::fromJson(
        QByteArray(calldata_string(&c, "json"))).object();
    calldata_free(&c);
    const auto rendition = info.value("rendition").toObject();
    const auto codec = rendition.value("videoCodec").toString();
    const auto aCodec = rendition.value("audioCodec").toString();
    const auto selectedHeight = rendition.value("height").toInt();
    const auto selectedWidth = rendition.value("width").toInt();
    const bool dimensionsMatch = selectedHeight > 0 &&
        selectedHeight == int(obs_source_get_height(s)) &&
        (!selectedWidth || selectedWidth == int(obs_source_get_width(s)));
    const bool cap = maxHeight <= 0 || selectedHeight <= maxHeight;
    const auto expectedCodec = qEnvironmentVariable("SMOKE_EXPECT_CODEC");
    const bool codecOk = !codec.isEmpty() &&
        (expectedCodec.isEmpty() || codec == expectedCodec);
    fprintf(stderr,"RENDITION_RECEIPT playing=%d metadata=%d codec=%s audio=%s height=%d fps=%.3f dimensions=%d cap=%d expected_codec=%d\n",
            playing,read,qPrintable(codec),qPrintable(aCodec),selectedHeight,
            rendition.value("fps").toDouble(),dimensionsMatch,cap,codecOk);
    queryDone = true;
    dimensions.join();
    obs_source_media_stop(s);pump();
    obs_remove_raw_video_callback(videoCb,nullptr);
    obs_remove_raw_audio_callback(0,mixedCb,nullptr);
    obs_source_remove_audio_capture_callback(s,audioCb,nullptr);
    obs_set_output_source(0,nullptr);obs_sceneitem_remove(item);obs_scene_release(scene);
    obs_source_release(s);obs_wait_for_destroy_queue();pump();obs_shutdown();
    return playing&&read&&dimensionsMatch&&cap&&codecOk?0:1;
  }
  const auto kickMode = qEnvironmentVariable("SMOKE_KICK");
  const bool liveMode =
      qEnvironmentVariableIntValue("SMOKE_TWITCH_LIVE") != 0 ||
      kickMode == "live";
  const bool clipMode =
      qEnvironmentVariableIntValue("SMOKE_TWITCH_CLIP") != 0 ||
      kickMode == "clip";
  const bool vodMode = qEnvironmentVariableIntValue("SMOKE_TWITCH_VOD") != 0 ||
                       kickMode == "vod";
  const bool repeatSmoke = qEnvironmentVariableIntValue("SMOKE_REPEAT") != 0;
  const bool lookaheadSmoke = qEnvironmentVariableIntValue("SMOKE_LOOKAHEAD") != 0;
  const bool resumeOnly = repeatSmoke || lookaheadSmoke ||
      qEnvironmentVariableIntValue("SMOKE_RESUME_ONLY") != 0;
  bool repeatPass = false;
  if (repeatSmoke && playing && !liveMode) {
    const QString initial = currentUrl(s);
    const QString nextUrl = qEnvironmentVariable("SMOKE_REPEAT_NEXT",
        "https://www.twitch.tv/videos/2931942986");
    std::unique_ptr<QWidget> controls(createMediaDockWidget(
        qEnvironmentVariable("SMOKE_MODULE_DATA",tmp.path()) + "/runtime",
        tmp.filePath("runtime")));
    controls->resize(360,600);controls->show();
    auto *shuffle = controls->findChild<QPushButton*>("media-queue-shuffle");
    auto *repeat = controls->findChild<QComboBox*>("media-queue-repeat");
    auto repeatSetting = [&]{
      auto *settings=obs_source_get_settings(s);
      auto mode=obs_data_get_int(settings,"repeat_mode");
      obs_data_release(settings);return mode;
    };
    auto chooseRepeat = [&](int mode){
      if (!repeat || !repeat->isEnabled()) return false;
      repeat->setCurrentIndex(mode);
      // Simulate a committed user selection; the same signal is emitted by
      // selecting an entry in the native combo popup.
      QMetaObject::invokeMethod(repeat,"activated",Qt::DirectConnection,Q_ARG(int,mode));
      return until(3,[&]{return repeatSetting()==mode&&repeat->currentIndex()==mode;});
    };
    std::atomic<int> starts{0},ends{0};
    auto countSignal=[](void*p,calldata_t*){++*static_cast<std::atomic<int>*>(p);};
    auto *signalsHandler=obs_source_get_signal_handler(s);
    signal_handler_connect(signalsHandler,"media_started",countSignal,&starts);
    signal_handler_connect(signalsHandler,"media_ended",countSignal,&ends);
    queueCommand(s,"append",qPrintable(nextUrl));
    queueCommand(s,"append",qPrintable(initial));
    bool populated=until(3,[&]{return queued(s).size()==2&&shuffle&&shuffle->isEnabled();});
    bool shuffled=false;
    if(populated){
      const auto original=queued(s);
      auto expected=original;expected.sort();
      for(int i=0;i<12&&!shuffled;++i){
        shuffle->click();
        shuffled=until(1,[&]{auto actual=queued(s);if(actual==original)return false;actual.sort();return actual==expected;});
      }
    }
    queueCommand(s,"clear");
    queueCommand(s,"append",qPrintable(nextUrl));
    bool seeded=until(3,[&]{return queued(s)==QStringList{nextUrl};});
    auto endAndRestart=[&](const QString &expectedUrl, const QStringList &expectedQueue){
      const auto n=starts.load(), e=ends.load(), samples=mixed.load(), pixels=changedFrames.load();
      const auto duration=obs_source_media_get_duration(s);
      if(duration<5000)return false;
      const auto target=duration-6000;
      if(target>obs_source_media_get_time(s)+500)obs_source_media_set_time(s,target);
      return until(45,[&]{
        return ends>e&&starts>n&&currentUrl(s)==expectedUrl&&queued(s)==expectedQueue&&
          obs_source_media_get_state(s)==OBS_MEDIA_STATE_PLAYING&&
          obs_source_media_get_time(s)>1000&&obs_source_media_get_time(s)<15000&&
          mixed>samples+15&&(audioMode||changedFrames>pixels+5);
      });
    };
    bool one=seeded&&chooseRepeat(1)&&endAndRestart(initial,{nextUrl});
    queueCommand(s,"autoplay","",-1,1);
    bool all=one&&chooseRepeat(2)&&endAndRestart(nextUrl,{initial});
    obs_source_media_stop(s);
    bool stopped=until(3,[&]{return obs_source_media_get_state(s)==OBS_MEDIA_STATE_STOPPED;});
    std::this_thread::sleep_for(800ms);
    stopped=stopped&&obs_source_media_get_state(s)==OBS_MEDIA_STATE_STOPPED&&queued(s)==QStringList{initial};
    signal_handler_disconnect(signalsHandler,"media_started",countSignal,&starts);
    signal_handler_disconnect(signalsHandler,"media_ended",countSignal,&ends);
    repeatPass=shuffled&&one&&all&&stopped;
    fprintf(stderr,"REPEAT_SMOKE shuffle=%d one=%d queue=%d stop=%d starts=%d ends=%d pass=%d\n",
      shuffled,one,all,stopped,starts.load(),ends.load(),repeatPass);
  }
  bool lookaheadPass=false;
  if (lookaheadSmoke && playing && !liveMode) {
    const bool enable=qEnvironmentVariableIntValue("SMOKE_LOOKAHEAD_ENABLE")!=0;
    const QString nextUrl=qEnvironmentVariable("SMOKE_REPEAT_NEXT","https://www.twitch.tv/videos/2931942986");
    std::atomic<qint64> endedAt{0},startedAt{0};
    auto stamp=[](void*p,calldata_t*){
      auto &value=*static_cast<std::atomic<qint64>*>(p);
      value=std::chrono::duration_cast<std::chrono::milliseconds>(
          std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    auto *handler=obs_source_get_signal_handler(s);
    signal_handler_connect(handler,"media_ended",stamp,&endedAt);
    signal_handler_connect(handler,"media_started",stamp,&startedAt);
    auto *settings=obs_data_create();
    obs_data_set_string(settings,"queue",QJsonDocument(QJsonArray{nextUrl}).toJson(QJsonDocument::Compact).constData());
    obs_data_set_bool(settings,"auto_advance",true);
    obs_data_set_bool(settings,"prefetch_next",enable);
    obs_source_update(s,settings);obs_data_release(settings);
    bool ready=until(3,[&]{return queued(s)==QStringList{nextUrl};});
    auto duration=obs_source_media_get_duration(s);
    const auto samples=mixed.load(),pixels=changedFrames.load();
    if(ready&&duration>30000)obs_source_media_set_time(s,duration-18000);
    bool advanced=ready&&duration>30000&&until(65,[&]{
      return endedAt>0&&startedAt>endedAt&&currentUrl(s)==nextUrl&&queued(s).isEmpty()&&
        obs_source_media_get_state(s)==OBS_MEDIA_STATE_PLAYING&&mixed>samples+15&&
        (audioMode||changedFrames>pixels+5)&&obs_source_media_get_time(s)>1000;
    });
    signal_handler_disconnect(handler,"media_ended",stamp,&endedAt);
    signal_handler_disconnect(handler,"media_started",stamp,&startedAt);
    obs_source_media_stop(s);
    bool stopped=until(3,[&]{return obs_source_media_get_state(s)==OBS_MEDIA_STATE_STOPPED;});
    lookaheadPass=advanced&&stopped;
    fprintf(stderr,"LOOKAHEAD_SMOKE enabled=%d advanced=%d gap_ms=%lld stopped=%d pass=%d\n",
      enable,advanced,(long long)(advanced?startedAt-endedAt:-1),stopped,lookaheadPass);
  }
  bool plainResume = false, resumeVideo = audioMode, dockResume = false;
  if (resumeOnly && !repeatSmoke && !lookaheadSmoke && playing && !liveMode) {
    obs_source_media_play_pause(s, true);
    bool paused = until(3, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PAUSED;
    });
    std::this_thread::sleep_for(1200ms);
    const auto changes = changedFrames.load(), samples = mixed.load();
    const auto before = obs_source_media_get_time(s);
    obs_source_media_play_pause(s, false);
    plainResume = paused && until(12, [&] {
                    return mixed > samples + 10 &&
                           obs_source_media_get_time(s) > before + 500;
                  });
    resumeVideo =
        audioMode || until(8, [&] { return changedFrames > changes + 5; });
    fprintf(stderr, "PLAIN_RESUME audio_clock=%d video_changed=%d frames=%d\n",
            plainResume, resumeVideo, changedFrames.load() - changes);
    auto moduleData = qEnvironmentVariable("SMOKE_MODULE_DATA", tmp.path());
    std::unique_ptr<QWidget> controls(createMediaDockWidget(
        moduleData + "/runtime", tmp.filePath("runtime")));
    controls->resize(360, 430);
    controls->show();
    auto *play = controls->findChild<QToolButton *>("media-play");
    if (play && until(3, [&] {
          return play->isEnabled() && play->toolTip() == "Pause";
        })) {
      const auto start = obs_source_media_get_time(s);
      const auto videoStart = changedFrames.load(), audioStart = mixed.load();
      play->click();
      bool pauseIntent = play->toolTip() == "Play";
      play->click();
      bool resumeIntent = play->toolTip() == "Pause";
      // The decoder runs asynchronously. Require actual advancing video/audio
      // well after both queued commands have had a chance to execute.
      bool advanced = until(10, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
               obs_source_media_get_time(s) > start + 1000 &&
               mixed > audioStart + 10 &&
               (audioMode || changedFrames > videoStart + 5);
      });
      // Pause through a different controller, not through this dock.
      until(3, [&] { return play->toolTip() == "Pause"; });
      obs_source_media_play_pause(s, true);
      bool externalPaused = until(3, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PAUSED;
      });
      auto externalStart = obs_source_media_get_time(s);
      play->click();
      bool externalResume =
          externalPaused && until(10, [&] {
            return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                   obs_source_media_get_time(s) > externalStart + 500;
          });
      dockResume = pauseIntent && resumeIntent && advanced && externalResume;
      fprintf(stderr,
              "DOCK_RESUME pause_intent=%d resume_intent=%d advancing=%d "
              "external=%d\n",
              pauseIntent, resumeIntent, advanced, externalResume);
    }
    controls.reset();
  }
  bool pause = false, seek = false, resume = false;
  if (playing && !repeatSmoke && !lookaheadSmoke && !liveMode) {
    obs_source_media_play_pause(s, true);
    until(3, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PAUSED;
    });
    auto before = obs_source_media_get_time(s);
    std::this_thread::sleep_for(700ms);
    auto after = obs_source_media_get_time(s);
    pause = obs_source_media_get_state(s) == OBS_MEDIA_STATE_PAUSED &&
            std::abs(after - before) < 300;
    auto target =
        audioMode    ? 10000
        : vodMode    ? 120000
        : clipMode   ? 10000
        : resumeOnly ? std::max<int64_t>(0, obs_source_media_get_time(s) - 1000)
                     : 45000;
    obs_source_media_set_time(s, target);
    obs_source_media_play_pause(s, false);
    seek = until(18, [&] {
      auto t = obs_source_media_get_time(s);
      return t >= target - 1000 && t < target + 20000;
    });
    auto n = mixed.load(), beforeVideo = changedFrames.load(),
         allBefore = allChanges.load(), litBefore = frames.load();
    resume = until(8, [&] { return mixed > n + 10; });
    bool seekVideo = !resumeOnly || audioMode ||
                     until(8, [&] { return changedFrames > beforeVideo + 5; });
    if (resumeOnly)
      resumeVideo = resumeVideo && seekVideo;
    if (resumeOnly)
      fprintf(stderr,
              "SEEK_RESUME video_changed=%d changed_frames=%d all_changes=%d "
              "nonblack=%d\n",
              seekVideo, changedFrames.load() - beforeVideo,
              allChanges.load() - allBefore, frames.load() - litBefore);
    fprintf(stderr, "CONTROL pause=%d seek=%d resume_audio=%d time=%lld\n",
            pause, seek, resume, (long long)obs_source_media_get_time(s));
  }
  if (resumeOnly) {
    queryDone = true;
    dimensions.join();
    obs_source_media_stop(s);
    auto weak = obs_source_get_weak_source(s);
    until(5, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
    });
    obs_wait_for_destroy_queue();
    pump();
    obs_remove_raw_video_callback(videoCb, nullptr);
    obs_remove_raw_audio_callback(0, mixedCb, nullptr);
    obs_source_remove_audio_capture_callback(s, audioCb, nullptr);
    obs_set_output_source(0, nullptr);
    obs_sceneitem_remove(item);
    obs_scene_release(scene);
    obs_source_release(s);
    for (int i = 0; i < 20; i++) {
      pump();
      std::this_thread::sleep_for(20ms);
    }
    bool released = until(8, [&] {
      obs_wait_for_destroy_queue();
      return obs_weak_source_expired(weak);
    });
    fprintf(stderr, "RESUME_TEARDOWN released=%d\n", released);
    obs_weak_source_release(weak);
    pump();
    obs_wait_for_destroy_queue();
    pump();
    obs_shutdown();
    if (repeatSmoke) return released && repeatPass ? 0 : 1;
    if (lookaheadSmoke) return released && lookaheadPass ? 0 : 1;
    return released && playing && plainResume && resumeVideo && dockResume &&
                   pause && seek && resume
               ? 0
               : 1;
  }
  auto moduleData = qEnvironmentVariable("SMOKE_MODULE_DATA", tmp.path());
  std::unique_ptr<QWidget> dock(createMediaDockWidget(
      moduleData + "/runtime",
      qEnvironmentVariable("SMOKE_MODULE_CONFIG", tmp.path()) +
          "/obs-streaming-media/runtime"));
  dock->resize(360, 430);
  dock->show();
  auto picker = dock->findChild<QComboBox *>("media-source-picker");
  auto entry = dock->findChild<QLineEdit *>("media-url");
  auto add = dock->findChild<QPushButton *>("media-queue-add");
  auto rows = dock->findChild<QListWidget *>("media-queue-list");
  auto up = dock->findChild<QToolButton *>("media-queue-up");
  auto remove = dock->findChild<QToolButton *>("media-queue-remove");
  auto nextButton = dock->findChild<QToolButton *>("media-next");
  auto title = dock->findChild<QLabel *>("media-title");
  auto thumb = dock->findChild<QLabel *>("media-thumbnail");
  bool widgetReady = picker && entry && add && rows && up && remove &&
                     nextButton && title && thumb && until(5, [&] {
                       return picker->count() == 1 &&
                              !title->text().isEmpty() &&
                              title->text() != "No video loaded";
                     });
  bool thumbnailReady =
      widgetReady && until(8, [&] { return !thumb->pixmap().isNull(); });
  fprintf(stderr, "DOCK widgets=%d thumbnail=%d\n", widgetReady,
          thumbnailReady);
  const bool generatedMode =
      qEnvironmentVariableIntValue("SMOKE_GENERATED_PREVIEW") != 0;
  bool generatedPass = !generatedMode;
  if (generatedMode && widgetReady && playing) {
    const auto before = mixed.load();
    bool captured = until(8, [&] {
      return thumb->property("generatedPreview").toBool() &&
             !thumb->pixmap().isNull();
    });
    if (captured)
      thumb->pixmap().save("build/generated-preview-smoke.png");
    auto playingUrl = currentUrl(s);
    entry->setText(playingUrl);
    add->click();
    bool cached = until(4, [&] {
      return rows->count() == 1 && !rows->item(0)->icon().isNull();
    });
    bool audioContinued = until(4, [&] { return mixed > before + 10; });
    generatedPass = captured && cached && audioContinued;
    fprintf(stderr,
            "GENERATED_PREVIEW captured=%d queue_cache=%d audio_continued=%d "
            "pass=%d\n",
            captured, cached, audioContinued, generatedPass);
    queueCommand(s, "clear", "", -1, -1);
    until(3, [&] { return queued(s).isEmpty(); });
  }

  if (widgetReady && !liveMode && !clipMode && !vodMode)
    dock->grab().save("build/dock-widget-preview.png");
  const bool recoveryMode = qEnvironmentVariableIntValue("SMOKE_RECOVERY") != 0;
  const bool importMode =
      qEnvironmentVariableIntValue("SMOKE_PLAYLIST_IMPORT") != 0;
  bool livePass = false;
  if (kickMode.isEmpty() && (liveMode || clipMode) && playing && widgetReady) {
    const QString upcoming = liveMode
                                 ? "https://clips.twitch.tv/"
                                   "HyperWimpyCourgetteLitty-FgZ8Z7UWKlWBjo2e"
                                 : "https://www.twitch.tv/lofigirl";
    auto author = dock->findChild<QLabel *>("media-author");
    bool currentInfo =
        author && author->text().contains("LofiGirl", Qt::CaseInsensitive) &&
        title->toolTip().contains("Reported qualities");
    entry->setText(upcoming);
    add->click();
    bool appended =
        until(3, [&] { return queued(s) == QStringList{upcoming}; });
    auto count = mixed.load();
    bool queueInfo = until(22, [&] {
      return rows->count() == 1 && !rows->item(0)->icon().isNull() &&
             rows->item(0)->toolTip().contains("Channel: LofiGirl") &&
             (clipMode || rows->item(0)->toolTip().contains("Category: Music"));
    });
    bool continued =
        mixed > count + 15 || until(8, [&] { return mixed > count + 15; });
    fprintf(stderr,
            "MEDIA_INFO current=%d thumbnail=%d queue=%d continuing=%d\n",
            currentInfo, thumbnailReady, queueInfo, continued);
    if (currentInfo && thumbnailReady && queueInfo)
      dock->grab().save(liveMode ? "build/twitch-live-info.png"
                                 : "build/twitch-clip-info.png");
    obs_source_media_stop(s);
    bool stoppedLive = until(5, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
    });
    livePass = currentInfo && thumbnailReady && queueInfo && appended &&
               continued && stoppedLive && queued(s) == QStringList{upcoming};
    fprintf(stderr,
            "TWITCH_MEDIA queue=%d continuing=%d stop=%d preserved=%d\n",
            appended, continued, stoppedLive, livePass);
  }
  bool vodPass = false;
  if (kickMode.isEmpty() && vodMode && playing && pause && seek && resume &&
      widgetReady) {
    const QString defaultUpcoming =
        QString::fromUtf8(argv[2]).endsWith("2928653119")
            ? "https://www.twitch.tv/videos/2931942986"
            : "https://www.twitch.tv/videos/2928653119";
    const QString upcoming =
        qEnvironmentVariable("SMOKE_TWITCH_VOD_NEXT", defaultUpcoming);
    auto author = dock->findChild<QLabel *>("media-author");
    auto durationLabel = dock->findChild<QLabel *>("media-queue-duration");
    bool currentInfo = author && !author->text().isEmpty() &&
                       title->toolTip().contains("Reported qualities");
    entry->setText(upcoming);
    add->click();
    bool queuedVod =
        until(3, [&] { return queued(s) == QStringList{upcoming}; });
    bool queueInfo = until(25, [&] {
      return rows->count() == 1 && !rows->item(0)->icon().isNull() &&
             rows->item(0)->toolTip().contains("Channel:") && durationLabel &&
             durationLabel->isVisible();
    });
    auto end = obs_source_media_get_duration(s);
    queueCommand(s, "autoplay", "", -1, 1);
    bool nearEnd = false, advanced = false, nextAudio = false;
    if (end > 120000 && queuedVod) {
      obs_source_media_set_time(s, end - 8000);
      nearEnd = until(25, [&] {
        auto t = obs_source_media_get_time(s);
        return t >= end - 10000 && t < end;
      });
      advanced = until(
          45, [&] { return currentUrl(s) == upcoming && queued(s).isEmpty(); });
      auto n = mixed.load();
      nextAudio =
          advanced && until(45, [&] {
            return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                   obs_source_media_get_time(s) > 1000 &&
                   obs_source_media_get_time(s) < 30000 && mixed > n + 15;
          });
    }
    fprintf(stderr,
            "VOD_INFO current=%d thumbnail=%d queued=%d metadata=%d "
            "duration=%lld near_end=%d advanced=%d next_audio=%d\n",
            currentInfo, thumbnailReady, queuedVod, queueInfo, (long long)end,
            nearEnd, advanced, nextAudio);
    vodPass = currentInfo && thumbnailReady && queuedVod && queueInfo &&
              nearEnd && advanced && nextAudio;
  }
  bool kickPass = false;
  if (!kickMode.isEmpty() && playing && widgetReady) {
    const QString upcoming = qEnvironmentVariable(
        "SMOKE_KICK_NEXT",
        "https://kick.com/xqc/clips/clip_01M7QZ864DK0K76T3Q16X01S9B");
    auto author = dock->findChild<QLabel *>("media-author");
    bool info = author && !author->text().isEmpty();
    bool liveCount = kickMode != "live" ||
                     title->toolTip().contains("Viewers at resolution");
    entry->setText(upcoming);
    add->click();
    bool appended =
        until(3, [&] { return queued(s) == QStringList{upcoming}; });
    auto n = mixed.load();
    bool queueInfo = until(15, [&] {
      return rows->count() == 1 &&
             rows->item(0)->toolTip().contains("Channel:") &&
             (!upcoming.contains("/clips/") || !rows->item(0)->icon().isNull());
    });
    bool continued = mixed > n + 10 || until(4, [&] { return mixed > n + 10; });
    bool advanced = true;
    if (!liveMode && qEnvironmentVariableIntValue("SMOKE_KICK_EOF")) {
      queueCommand(s, "autoplay", "", -1, 1);
      auto end = obs_source_media_get_duration(s);
      obs_source_media_set_time(s, std::max<int64_t>(0, end - 8000));
      advanced = until(
          45, [&] { return currentUrl(s) == upcoming && queued(s).isEmpty(); });
      auto before = mixed.load();
      advanced =
          advanced && until(30, [&] {
            return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                   mixed > before + 15;
          });
      fprintf(stderr, "KICK_EOF advanced=%d\n", advanced);
    }
    obs_source_media_stop(s);
    bool stopped = until(5, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
    });
    kickPass = info && liveCount && appended && queueInfo && continued &&
               stopped && advanced && (kickMode != "clip" || thumbnailReady) &&
               (liveMode || (pause && seek && resume));
    fprintf(stderr,
            "KICK mode=%s info=%d viewers=%d thumbnail=%d queued=%d "
            "queue_info=%d continuing=%d stopped=%d pass=%d\n",
            qPrintable(kickMode), info, liveCount, thumbnailReady, appended,
            queueInfo, continued, stopped, kickPass);
  }
  bool audioPass = false;
  if (audioMode && !importMode && playing && pause && seek && resume &&
      widgetReady) {
    auto nextUrl = qEnvironmentVariable("SMOKE_AUDIO_NEXT",
                                        "https://youtu.be/aqz-KE-bpKQ");
    entry->setText(nextUrl);
    add->click();
    bool appended = until(4, [&] { return queued(s) == QStringList{nextUrl}; });
    bool metadata = until(24, [&] {
      return rows->count() == 1 && !rows->item(0)->icon().isNull();
    });
    auto end = obs_source_media_get_duration(s);
    queueCommand(s, "autoplay", "", -1, 1);
    bool advanced = false, nextAudio = false;
    if (appended && end > 12000) {
      obs_source_media_set_time(s, end - 5000);
      advanced = until(
          40, [&] { return currentUrl(s) == nextUrl && queued(s).isEmpty(); });
      auto before = mixed.load();
      nextAudio =
          advanced && until(35, [&] {
            return mixed > before + 15 &&
                   obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING;
          });
    }
    obs_source_media_stop(s);
    bool stopped = until(5, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
    });
    audioPass = appended && metadata && thumbnailReady && advanced &&
                nextAudio && stopped && frames == 0;
    fprintf(stderr,
            "AUDIO_ONLY queue=%d metadata=%d artwork=%d advanced=%d "
            "next_audio=%d stopped=%d frames=%d pass=%d\n",
            appended, metadata, thumbnailReady, advanced, nextAudio, stopped,
            frames.load(), audioPass);
  }
  bool importPass = false;
  bool recoveryPass = false;
  bool queueEdit = false, nextPlayback = false, stopped = false,
       autoNext = false;
  if (importMode && playing && pause && seek && resume && widgetReady) {
    auto label = dock->findChild<QLabel *>("media-import-status");
    auto cancel = dock->findChild<QToolButton *>("media-import-cancel");
    auto total = dock->findChild<QLabel *>("media-queue-duration");
    auto playList = dock->findChild<QPushButton *>("media-url-play");
    const QString link = qEnvironmentVariable(
        "SMOKE_PLAYLIST_URL",
        "https://www.youtube.com/playlist?list=UUSMOQeBJ2RAnuFungnQOxLg");
    const int expected = qEnvironmentVariableIntValue("SMOKE_PLAYLIST_COUNT");
    const int importedCount = expected > 0 ? std::min(expected + 1, 100) : 100;
    const int playCount = expected > 0 ? std::min(expected, 100) : 100;
    const QString old = "https://youtu.be/jNQXAC9IVRw";
    auto start = currentUrl(s);
    queueCommand(s, "append", qPrintable(old));
    bool seeded = until(3, [&] { return queued(s) == QStringList{old}; });
    entry->setText(link);
    add->click();
    bool cancellable = cancel && cancel->isVisible();
    if (cancellable)
      cancel->click();
    bool cancelled = cancellable && until(3, [&] {
                       return label && label->text().contains("cancelled") &&
                              queued(s) == QStringList{old};
                     });
    until(3, [&] { return add->isEnabled(); });
    auto position = obs_source_media_get_time(s);
    entry->setText(link);
    add->click();
    bool imported = until(55, [&] {
      return label && label->text().startsWith("Imported") &&
             queued(s).size() == importedCount;
    });
    const int expectedSkipped =
        qEnvironmentVariableIntValue("SMOKE_PLAYLIST_SKIPPED");
    const bool skippedCorrect =
        expectedSkipped == 0 ||
        (label && label->text().contains(
                      QString("%1 unavailable skipped").arg(expectedSkipped)));
    auto importedQueue = queued(s);
    bool uninterrupted =
        imported && currentUrl(s) == start && importedQueue.first() == old &&
        obs_source_media_get_time(s) > position &&
        obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING;
    bool metadata = until(audioMode ? 25 : 5, [&] {
      return rows->count() == importedCount &&
             rows->item(1)->text() != mediaLabel(importedQueue.value(1)) &&
             total && !total->text().isEmpty();
    });
    fprintf(stderr,
            "IMPORT_QUEUE seeded=%d cancelled=%d imported=%d uninterrupted=%d "
            "metadata=%d count=%lld summary=%s\n",
            seeded, cancelled, imported, uninterrupted, metadata,
            (long long)importedQueue.size(),
            qPrintable(label ? label->text() : QString()));
    queueCommand(s, "clear", "");
    until(3, [&] { return queued(s).isEmpty(); });
    queueCommand(s, "append", qPrintable(old));
    until(3, [&] { return queued(s) == QStringList{old}; });
    if (playList) {
      entry->setText(link);
      playList->click();
    }
    bool started = imported && until(55, [&] {
                     return label && label->text().contains("first selected") &&
                            currentUrl(s) == importedQueue.value(1) &&
                            queued(s).size() == playCount &&
                            queued(s).last() == old;
                   });
    auto settings = obs_source_get_settings(s);
    bool autoAdvance = obs_data_get_bool(settings, "auto_advance");
    obs_data_release(settings);
    auto n = mixed.load();
    bool newPlayback =
        started && until(40, [&] {
          return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                 mixed > n + 10;
        });
    fprintf(stderr, "IMPORT_PLAY selected=%d autoplay=%d playback=%d\n",
            started, autoAdvance, newPlayback);
    importPass = seeded && cancelled && imported && uninterrupted && metadata &&
                 skippedCorrect && started && autoAdvance && newPlayback;
  }
  if (recoveryMode && playing && pause && seek && resume && widgetReady) {
    // Simulate an unexpected decoder stop through the real libobs child
    // transport. This is not a simulated network outage.
    obs_source_t *child = nullptr;
    obs_source_enum_active_sources(
        s,
        [](obs_source_t *, obs_source_t *c, void *param) {
          auto out = static_cast<obs_source_t **>(param);
          if (!*out)
            *out = obs_source_get_ref(c);
        },
        &child);
    const char *upcoming = "https://youtu.be/jNQXAC9IVRw";
    queueCommand(s, "append", upcoming);
    bool appended =
        until(3, [&] { return queued(s) == QStringList{upcoming}; });
    auto oldPos = obs_source_media_get_time(s);
    auto n = mixed.load();
    bool reconnect = false, resumed = false, cancelled = false;
    if (child && appended) {
      obs_source_media_stop(child);
      reconnect = until(5, [&] {
        return obs_source_media_get_state(s) == OBS_MEDIA_STATE_OPENING;
      });
      resumed =
          reconnect && until(65, [&] {
            auto pos = obs_source_media_get_time(s);
            return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                   std::abs(pos - oldPos) < 5000 && mixed > n + 15;
          });
      if (resumed) {
        obs_source_media_stop(child);
        bool waiting = until(5, [&] {
          return obs_source_media_get_state(s) == OBS_MEDIA_STATE_OPENING;
        });
        obs_source_media_stop(s);
        cancelled =
            waiting && until(3, [&] {
              return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
            });
        for (int i = 0; i < 45; ++i) {
          pump();
          std::this_thread::sleep_for(100ms);
        }
        cancelled = cancelled &&
                    obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
      }
      obs_source_release(child);
    }
    bool preserved = queued(s) == QStringList{upcoming};
    fprintf(stderr,
            "RECOVERY reconnect=%d resumed=%d cancelled=%d queue=%d "
            "original_position=%lld\n",
            reconnect, resumed, cancelled, preserved, (long long)oldPos);
    recoveryPass = reconnect && resumed && cancelled && preserved;
  }
  if (!audioMode && !liveMode && !clipMode && !vodMode && !importMode &&
      !recoveryMode && playing && pause && seek && resume && widgetReady) {
    const char *other = "https://youtu.be/aqz-KE-bpKQ";
    const char *third = "https://youtu.be/jNQXAC9IVRw";
    entry->setText(third);
    add->click();
    entry->setText(other);
    add->click();
    queueEdit =
        until(3, [&] { return queued(s) == QStringList{third, other}; });
    until(3, [&] { return rows->count() == 2; });
    bool playlistMetadata = until(18, [&] {
      return rows->count() == 2 && rows->item(0)->text() != "jNQXAC9IVRw" &&
             !rows->item(0)->icon().isNull() &&
             rows->item(1)->text() != "aqz-KE-bpKQ" &&
             !rows->item(1)->icon().isNull();
    });
    fprintf(stderr, "PLAYLIST_METADATA %d\n", playlistMetadata);
    if (playlistMetadata)
      dock->grab().save("build/playlist-preview.png");
    queueEdit = queueEdit && playlistMetadata;
    rows->setCurrentRow(1);
    if (qEnvironmentVariableIntValue("SMOKE_PLAYLIST_DRAG")) {
      auto from = rows->viewport()->mapToGlobal(
          rows->visualItemRect(rows->item(1)).center());
      auto to = rows->viewport()->mapToGlobal(
          rows->visualItemRect(rows->item(0)).topLeft() + QPoint(16, 4));
      bool launched = QProcess::startDetached(
          "python3", {"tests/playlist-drag-smoke.py", QString::number(from.x()),
                      QString::number(from.y()), QString::number(to.x()),
                      QString::number(to.y())});
      queueEdit = queueEdit && launched;
    } else
      up->click();
    queueEdit = queueEdit && until(3, [&] {
                  return queued(s) == QStringList{other, third};
                });
    fprintf(stderr, "PLAYLIST_REORDER %d\n", queueEdit);
    until(3, [&] {
      return rows->count() == 2 &&
             rows->item(1)->data(Qt::UserRole).toString() == third;
    });
    rows->setCurrentRow(1);
    remove->click();
    queueEdit =
        queueEdit && until(3, [&] { return queued(s) == QStringList{other}; });
    auto before = mixed.load();
    until(3, [&] { return nextButton->isEnabled(); });
    nextButton->click();
    bool changed =
        until(5, [&] { return currentUrl(s) == other && queued(s).isEmpty(); });
    nextPlayback =
        changed && until(45, [&] {
          return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                 obs_source_media_get_time(s) > 1000 &&
                 obs_source_media_get_time(s) < 20000 && mixed > before + 15;
        });
    // Force a seek near the end, then let the actual decoder finish naturally.
    queueCommand(s, "append", argv[2]);
    queueCommand(s, "autoplay", "", -1, 1);
    until(3, [&] { return queued(s) == QStringList{argv[2]}; });
    auto end = obs_source_media_get_duration(s);
    if (nextPlayback && end > 10000) {
      obs_source_media_set_time(s, end - 8000);
      bool nearEnd = until(18, [&] {
        auto t = obs_source_media_get_time(s);
        return t >= end - 10000 && t < end;
      });
      fprintf(stderr, "EOF_SEEK observed=%d time=%lld duration=%lld\n", nearEnd,
              (long long)obs_source_media_get_time(s), (long long)end);
      bool advanced = until(
          30, [&] { return currentUrl(s) == argv[2] && queued(s).isEmpty(); });
      auto n = mixed.load();
      autoNext =
          advanced && until(45, [&] {
            return obs_source_media_get_state(s) == OBS_MEDIA_STATE_PLAYING &&
                   obs_source_media_get_time(s) > 1000 &&
                   obs_source_media_get_time(s) < 20000 && mixed > n + 10;
          });
    }
    fprintf(stderr, "AUTO_NEXT %d\n", autoNext);
    // Stop must preserve the actual queue, even when an earlier assertion
    // fails.
    queueCommand(s, "autoplay", "", -1, 0);
    auto expected = queued(s);
    expected.append(third);
    queueCommand(s, "append", third);
    bool appended = until(3, [&] { return queued(s) == expected; });
    obs_source_media_stop(s);
    stopped = until(3, [&] {
      return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
    });
    std::this_thread::sleep_for(500ms);
    stopped = stopped && appended && queued(s) == expected;
    fprintf(stderr, "QUEUE edit=%d next_playback=%d stop_preserves_queue=%d\n",
            queueEdit, nextPlayback, stopped);
  }
  dock.reset();
  queryDone = true;
  dimensions.join();
  fprintf(stderr, "DIMENSION_QUERIES %u\n", dimensionQueries.load());
  obs_source_media_stop(s);
  auto weak = obs_source_get_weak_source(s);
  auto sceneWeak = obs_source_get_weak_source(obs_scene_get_source(scene));
  // Drain the queued media stop before removing the owning scene item.
  until(5, [&] {
    return obs_source_media_get_state(s) == OBS_MEDIA_STATE_STOPPED;
  });
  obs_wait_for_destroy_queue();
  pump();
  obs_remove_raw_audio_callback(0, mixedCb, nullptr);
  obs_remove_raw_video_callback(videoCb, nullptr);
  obs_source_remove_audio_capture_callback(s, audioCb, nullptr);
  obs_set_output_source(0, nullptr);
  obs_sceneitem_remove(item);
  obs_scene_release(scene);
  obs_source_release(s);
  for (int i = 0; i < 20; i++) {
    pump();
    std::this_thread::sleep_for(20ms);
  }
  bool released = until(8, [&] {
    obs_wait_for_destroy_queue();
    return obs_weak_source_expired(weak);
  });
  fprintf(stderr,
          "TEARDOWN refs_released=%d source_expired=%d scene_expired=%d\n",
          released, obs_weak_source_expired(weak),
          obs_weak_source_expired(sceneWeak));
  obs_weak_source_release(weak);
  obs_weak_source_release(sceneWeak);
  pump();
  obs_wait_for_destroy_queue();
  pump();
  obs_shutdown();
  return dimensionQueries > 100 && released && playing && widgetReady &&
                 generatedPass &&
                 (audioMode ? (importMode ? importPass : audioPass)
                  : !kickMode.isEmpty()
                      ? kickPass
                      : (vodMode
                             ? vodPass
                             : ((liveMode || clipMode)
                                    ? (livePass &&
                                       (!clipMode || (pause && seek && resume)))
                                    : (pause && seek && resume &&
                                       (importMode ? importPass
                                        : recoveryMode
                                            ? recoveryPass
                                            : (queueEdit && nextPlayback &&
                                               stopped && autoNext))))))
             ? 0
             : 1;
}
