#include <obs.h>
#include <obs-module.h>
#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>
#include <cstdlib>
#include <dlfcn.h>

static void check(bool ok, const char *message) {
  if (!ok) {
    std::fprintf(stderr, "MODULE_LIFETIME_FAIL %s\n", message);
    std::exit(1);
  }
}

static bool load(const char *path, const char *data) {
  obs_module_t *module = nullptr;
  return obs_open_module(&module, path, data) == MODULE_SUCCESS &&
         obs_init_module(module);
}

int main(int argc, char **argv) {
  check(argc == 4, "module, FFmpeg module and data arguments");
  check(!QCoreApplication::instance(), "test starts without a Qt application");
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
  for (const char *name : {"yt-dlp", "deno"}) {
    QFile fixture(temporary.filePath(QString("runtime/") + name));
    check(fixture.open(QIODevice::WriteOnly | QIODevice::NewOnly),
          "runtime fixture");
    const QByteArray body = name[0] == 'y'
        ? QByteArray("#!/bin/sh\nsleep 1\nexit 1\n")
        : QByteArray("#!/bin/sh\nexit 0\n");
    check(fixture.write(body) == body.size(), "runtime bytes");
    fixture.close();
    check(fixture.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                                 QFileDevice::ExeOwner),
          "runtime permissions");
  }
  obs_module_t *coreModule = nullptr;
  check(obs_open_module(&coreModule, argv[1], qPrintable(temporary.path())) == MODULE_SUCCESS &&
            obs_init_module(coreModule),
        "Core module load");
  check(QCoreApplication::instance(), "Core created the Qt application");
  check(load(argv[2], argv[3]), "FFmpeg module load");
  auto *settings = obs_data_create();
  obs_data_set_string(settings, "url",
                      "https://www.youtube.com/watch?v=aqz-KE-bpKQ");
  auto *source = obs_source_create_private("streaming_media_audio",
                                           "Live at module unload", settings);
  check(source, "live source");
  obs_data_release(settings);
  auto unload = reinterpret_cast<void (*)()>(
      dlsym(obs_get_module_lib(coreModule), "obs_module_unload"));
  check(unload, "module unload export");
  unload();
  obs_source_release(source);
  obs_wait_for_destroy_queue();
  check(QCoreApplication::instance(),
        "Core application survives remaining source teardown");
  obs_shutdown();
  delete QCoreApplication::instance();
  std::puts("MODULE_LIFETIME_PASS");
  return 0;
}
