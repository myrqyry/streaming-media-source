#include "resume-bookmark.hpp"
#include <obs.h>
#include <obs-module.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

static void check(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "AUDIO_UPDATE_FAIL %s\n", message);
    std::exit(1);
  }
}

template<class F> bool waitFor(F predicate) {
  const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(4);
  do {
    if (predicate())
      return true;
    QCoreApplication::processEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(10));
  } while (std::chrono::steady_clock::now() < deadline);
  return false;
}

static QJsonObject snapshot(obs_source_t *source, int64_t seen = 0) {
  calldata_t call;
  calldata_init(&call);
  calldata_set_int(&call, "seenRev", seen);
  check(proc_handler_call(obs_source_get_proc_handler(source),
                          "streaming_media_snapshot_v1", &call),
        "snapshot procedure");
  QJsonObject result{
      {"revision", QString::number(calldata_int(&call, "rev"))},
      {"full", calldata_bool(&call, "full")},
      {"queue", QString::fromUtf8(calldata_string(&call, "queue"))},
      {"autoAdvance", calldata_bool(&call, "autoAdvance")},
      {"phase", QString::fromUtf8(calldata_string(&call, "phase"))}};
  calldata_free(&call);
  return result;
}

static bool load(const char *path, const char *data) {
  obs_module_t *module = nullptr;
  return obs_open_module(&module, path, data) == MODULE_SUCCESS &&
         obs_init_module(module);
}

int main(int argc, char **argv) {
  QCoreApplication app(argc, argv);
  check(argc == 4, "module, FFmpeg module and data arguments");
  QTemporaryDir temporary;
  check(temporary.isValid(), "temporary directory");
  check(obs_startup("en-US", qPrintable(temporary.path()), nullptr),
        "OBS startup");
  obs_audio_info audio{48000, SPEAKERS_STEREO};
  check(obs_reset_audio(&audio), "audio reset");
  obs_video_info video{};
  video.graphics_module = "libobs-opengl";
  video.fps_num = 60;
  video.fps_den = 1;
  video.base_width = video.base_height = video.output_width = video.output_height = 32;
  video.output_format = VIDEO_FORMAT_RGBA;
  check(obs_reset_video(&video) == OBS_VIDEO_SUCCESS, "video reset");
  check(QDir().mkpath(temporary.filePath("runtime")), "runtime directory");
  const QString countPath = temporary.filePath("resolve-count");
  for (const char *name : {"yt-dlp", "deno"}) {
    QFile fixture(temporary.filePath(QString("runtime/") + name));
    check(fixture.open(QIODevice::WriteOnly | QIODevice::NewOnly),
          "runtime fixture");
    QByteArray body = "#!/bin/sh\nexit 0\n";
    if (name[0] == 'y')
      body = "#!/bin/sh\necho resolve >> '" + countPath.toUtf8() +
             "'\necho 'ERROR: This video is private' >&2\nexit 1\n";
    check(fixture.write(body) == body.size(), "runtime bytes");
    fixture.close();
    check(fixture.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                 QFileDevice::ExeOwner),
          "runtime permissions");
  }
  check(load(argv[2], argv[3]) && load(argv[1], qPrintable(temporary.path())),
        "module load");

  auto *settings = obs_data_create();
  auto *source = obs_source_create_private("streaming_media_audio",
                                           "Deferred audio settings", settings);
  check(source, "audio source");
  const QString first = "https://www.youtube.com/watch?v=aqz-KE-bpKQ";
  const QString second = "https://www.youtube.com/watch?v=jNQXAC9IVRw";
  std::thread updates([&] {
    for (int i = 0; i < 128; ++i) {
      auto *patch = obs_data_create();
      obs_data_set_string(patch, "queue",
                          QJsonDocument(QJsonArray{i % 2 ? first : second})
                              .toJson(QJsonDocument::Compact).constData());
      obs_data_set_bool(patch, "auto_advance", i % 2);
      obs_source_update(source, patch);
      obs_data_release(patch);
    }
  });
  updates.join();
  auto *finalPatch = obs_data_create();
  obs_data_set_string(finalPatch, "queue",
                      QJsonDocument(QJsonArray{first}).toJson(QJsonDocument::Compact).constData());
  obs_data_set_bool(finalPatch, "auto_advance", true);
  obs_source_update(source, finalPatch);
  obs_data_release(finalPatch);
  check(waitFor([&] {
          const auto current = snapshot(source);
          return QJsonDocument::fromJson(current.value("queue").toString().toUtf8()).array() ==
                     QJsonArray{first} &&
                 current.value("autoAdvance").toBool();
        }),
        "concurrent audio settings converge on the video tick");
  auto *selection = obs_data_create();
  obs_data_set_string(selection, "url", qPrintable(first));
  obs_source_update(source, selection);
  check(waitFor([&] { return snapshot(source).value("phase").toString() == "error"; }),
        "synthetic selection reaches terminal error");
  auto resolveCount = [&] {
    QFile count(countPath);
    return count.open(QIODevice::ReadOnly) ? count.readAll().count('\n') : 0;
  };
  check(resolveCount() == 1, "one initial resolution");
  obs_data_set_string(selection, "queue",
                      QJsonDocument(QJsonArray{second}).toJson(QJsonDocument::Compact).constData());
  obs_source_update(source, selection);
  check(waitFor([&] {
          return QJsonDocument::fromJson(snapshot(source).value("queue").toString().toUtf8()).array() ==
                 QJsonArray{second};
        }),
        "queue-only patch applied");
  std::this_thread::sleep_for(std::chrono::milliseconds(100));
  check(resolveCount() == 1 && snapshot(source).value("phase").toString() == "error",
        "queue-only patch preserves playback defaults without re-resolving");
  obs_data_release(selection);
  obs_source_release(source);
  obs_data_release(settings);

  const QString url = "unsupported";
  auto *stoppedSettings = obs_data_create();
  obs_data_set_string(stoppedSettings, "url", qPrintable(url));
  obs_data_set_bool(stoppedSettings, "resume_on_startup", true);
  auto *stopped = obs_source_create_private("streaming_media_audio",
                                            "Deferred bookmark restoration",
                                            stoppedSettings);
  check(stopped, "bookmark source");
  const QString uuid = QString::fromUtf8(obs_source_get_uuid(stopped));
  auto *privateSettings = obs_source_get_private_settings(stopped);
  obs_data_set_string(privateSettings, "resume_bookmark",
                      qPrintable(encodeResume(uuid, url, {ResumeMode::Stopped, 0})));
  obs_data_release(privateSettings);
  obs_source_load(stopped);
  check(waitFor([&] {
          return obs_source_media_get_state(stopped) == OBS_MEDIA_STATE_STOPPED;
        }),
        "bookmark restoration applies on the source tick");
  obs_source_release(stopped);
  obs_data_release(stoppedSettings);
  obs_wait_for_destroy_queue();
  obs_shutdown();
  std::puts("AUDIO_UPDATE_PASS");
  return 0;
}
