// Native OBS showcase of controlled local media, with no external provider
// contact.
#include <QAction>
#include <QApplication>
#include <QCheckBox>
#include <QComboBox>
#include <QCursor>
#include <QDialog>
#include <QDockWidget>
#include <QElapsedTimer>
#include <QFile>
#include <QFontInfo>
#include <QPalette>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QMainWindow>
#include <QPushButton>
#include <QScreen>
#include <QTest>
#include <QTimer>
#include <QToolButton>
#include <atomic>
#include <functional>
#include <obs-frontend-api.h>
#include <obs-module.h>
OBS_DECLARE_MODULE()
static int fails = 0, shots = 0;
static QString output;
static QMainWindow *mainwin;
static void check(const char *n, bool b) {
  blog(b ? LOG_INFO : LOG_ERROR, "SM_PAGES %s=%d", n, b);
  if (!b)
    ++fails;
}
static bool wait(const std::function<bool()> &f, int ms = 10000) {
  QElapsedTimer t;
  t.start();
  while (t.elapsed() < ms) {
    if (f())
      return true;
    QTest::qWait(100);
  }
  return f();
}
static void shot(QWidget *w, const QString &name) {
  QTest::qWait(350);
  QApplication::processEvents();
  QCursor::setPos(1598, 998);
  auto p = w->mapToGlobal(QPoint(0, 0));
  auto pix = w->screen()->grabWindow(0, p.x(), p.y(), w->width(), w->height());
  bool ok = !pix.isNull() && pix.width() > 250 && pix.height() > 150 &&
            pix.save(output + "/" + name + ".png");
  check(qPrintable("shot-" + name), ok);
  if (ok)
    ++shots;
}
static QDialog *props() {
  for (auto *w : QApplication::topLevelWidgets())
    if (w->isVisible() && w->inherits("OBSBasicProperties"))
      return qobject_cast<QDialog *>(w);
  return nullptr;
}
static bool propertyShot(obs_source_t *s, const QString &name) {
  obs_frontend_open_source_properties(s);
  if (!wait([] { return props() != nullptr; }, 3000))
    return false;
  auto *d = props();
  d->resize(1160, 850);
  d->move(180, 60);
  shot(d, name);
  d->close();
  return wait([] { return props() == nullptr; }, 3000);
}
static void audioCapture(void *p, obs_source_t *, const struct audio_data *a,
                         bool muted) {
  if (!muted && a && a->frames && a->data[0])
    ++*static_cast<std::atomic<int> *>(p);
}
static void run() {
  mainwin = static_cast<QMainWindow *>(obs_frontend_get_main_window());
  output = qEnvironmentVariable("SM_PAGE_SHOTS");
  const auto expectedColor = qEnvironmentVariable("SM_PAGE_WINDOW_COLOR");
  const auto color = QApplication::palette().color(QPalette::Window).name();
  const auto family = QFontInfo(mainwin->font()).family();
  blog(LOG_INFO, "SM_PAGES_THEME theme=%s window=%s font=%s",
       qPrintable(qEnvironmentVariable("SM_PAGE_THEME")), qPrintable(color),
       qPrintable(family));
  if (!expectedColor.isEmpty()) {
    check("colorway-palette", color == expectedColor);
    check("colorway-font", family.contains("Bricolage Grotesque", Qt::CaseInsensitive));
  }

  auto *dock = mainwin->findChild<QDockWidget *>("streaming-media-dock");
  if (!dock)
    for (auto *d : mainwin->findChildren<QDockWidget *>())
      if (d->windowTitle() == "Streaming Media")
        dock = d;
  check("dock", dock != nullptr);
  if (!dock) {
    mainwin->close();
    return;
  }
  mainwin->resize(1530, 900);
  mainwin->move(20, 20);
  mainwin->addDockWidget(Qt::RightDockWidgetArea, dock);
  dock->setFloating(false);
  dock->show();
  dock->raise();
  mainwin->resizeDocks({dock}, {480}, Qt::Horizontal);
  auto *s = obs_frontend_get_current_scene();
  auto *video = obs_source_create("streaming_media_youtube", "Workshop video",
                                  nullptr, nullptr);
  auto *audio = obs_source_create("streaming_media_audio", "Calibration audio",
                                  nullptr, nullptr);
  check("source-types", s && video && audio);
  if (!s || !video || !audio) {
    if (s)
      obs_source_release(s);
    if (video)
      obs_source_release(video);
    if (audio)
      obs_source_release(audio);
    mainwin->close();
    return;
  }
  auto *scene = obs_scene_from_source(s);
  auto *vi = obs_scene_add(scene, video);
  auto *ai = obs_scene_add(scene, audio);
  obs_sceneitem_select(ai, false);
  obs_sceneitem_select(vi, false);
  struct vec2 scale;
  scale.x = scale.y = 1.5f;
  obs_sceneitem_set_scale(vi, &scale);
  auto *picker = dock->findChild<QComboBox *>("media-source-picker");
  auto *url = dock->findChild<QLineEdit *>("media-url");
  auto *play = dock->findChild<QPushButton *>("media-url-play");
  auto *queue = dock->findChild<QPushButton *>("media-queue-add");
  auto *list = dock->findChild<QListWidget *>("media-queue-list");
  auto *transport = dock->findChild<QToolButton *>("media-play");
  auto *thumb = dock->findChild<QLabel *>("media-thumbnail");
  auto *title = dock->findChild<QLabel *>("media-title");
  auto *status = dock->findChild<QLabel *>("media-status");
  check("controls", picker && url && play && queue && list && transport &&
                        thumb && title && status);
  if (!picker || !url || !play || !queue || !list || !transport || !thumb ||
      !title || !status) {
    obs_source_release(video);
    obs_source_release(audio);
    obs_source_release(s);
    mainwin->close();
    return;
  }
  auto select = [&](const char *name) {
    if (!wait([&] { return picker->findText(name) >= 0; }))
      return false;
    picker->setCurrentIndex(picker->findText(name));
    QTest::qWait(350);
    return picker->currentText() == name;
  };
  auto submit = [&](const char *u, bool immediate) {
    url->setText(u);
    QTest::mouseClick(immediate ? play : queue, Qt::LeftButton);
    QTest::qWait(300);
  };
  auto playing = [&](obs_source_t *source) {
    return obs_source_media_get_state(source) == OBS_MEDIA_STATE_PLAYING &&
           obs_source_media_get_time(source) > 500;
  };
  check("select-video", select("Workshop video"));
  submit("https://www.youtube.com/watch?v=smDemo00001", true);
  bool vp = wait(
      [&] {
        return playing(video) && obs_source_get_width(video) == 1280 &&
               thumb->property("generatedPreview").toBool();
      },
      18000);
  blog(LOG_INFO, "SM_PAGES_STATE video state=%d width=%u time=%lld status=%s",
       obs_source_media_get_state(video), obs_source_get_width(video),
       (long long)obs_source_media_get_time(video), qPrintable(status->text()));
  check("real-video-decoder", vp);
  if (vp) {
    submit("https://clips.twitch.tv/FixtureStudioClip", false);
    submit("https://kick.com/fixture-studio", false);
    submit("https://www.tiktok.com/@fixture/video/1234567890123456789", false);
    check("mixed-queue", wait([&] { return list->count() == 3; }, 6000));
    QTest::qWait(1800);
    check("video-title", title->text().contains("Studio session"));
    obs_sceneitem_select(vi, false);
    obs_sceneitem_select(ai, false);
    QTest::qWait(200);
    shot(mainwin, "studio");
    shot(dock, "video-dock");
    QTest::mouseClick(transport, Qt::LeftButton);
    check("paused", wait(
                        [&] {
                          return obs_source_media_get_state(video) ==
                                 OBS_MEDIA_STATE_PAUSED;
                        },
                        5000));
    shot(dock, "paused");
    // Playback is paused for the import capture. The separate paused-seek
    // observation with a static, sparse-keyframe fixture was inconclusive;
    // this showcase qualifies actual pause, resume and queue behavior only.
    submit("https://www.youtube.com/playlist?list=PLFixtureStudioDemo", false);
    check("collection-import", wait([&] { return list->count() == 5; }, 6000));
    QTest::qWait(900);
    shot(dock, "playlist-import");
    QCheckBox *advance = nullptr;
    for (auto *c : dock->findChildren<QCheckBox *>())
      if (c->text() == "Auto advance") {
        advance = c;
        break;
      }
    if (advance && !advance->isChecked())
      QTest::mouseClick(advance, Qt::LeftButton);
    check("auto-advance", wait(
                              [&] {
                                auto *d = obs_source_get_settings(video);
                                bool yes = obs_data_get_bool(d, "auto_advance");
                                obs_data_release(d);
                                return yes;
                              },
                              3000));
    auto *repeat = dock->findChild<QComboBox *>("media-queue-repeat");
    if (repeat) {
      repeat->setFocus();
      QTest::keyClick(repeat, Qt::Key_End);
    }
    check("repeat-control", wait(
                                [&] {
                                  auto *d = obs_source_get_settings(video);
                                  auto n = obs_data_get_int(d, "repeat_mode");
                                  obs_data_release(d);
                                  return n == 2 && repeat &&
                                         repeat->currentIndex() == 2;
                                },
                                3000));
    shot(dock, "repeat-queue");
    check("video-properties", propertyShot(video, "video-properties"));
    QTest::mouseClick(transport, Qt::LeftButton);
    check("resumed", wait([&] { return playing(video); }, 6000));
    QTest::mouseClick(transport, Qt::LeftButton);
    check("video-paused-before-audio",
          wait(
              [&] {
                return obs_source_media_get_state(video) ==
                       OBS_MEDIA_STATE_PAUSED;
              },
              5000));
  }
  obs_sceneitem_select(vi, false);
  obs_sceneitem_select(ai, true);
  check("select-audio", select("Calibration audio"));
  std::atomic<int> blocks{0};
  obs_source_add_audio_capture_callback(audio, audioCapture, &blocks);
  submit("https://soundcloud.com/fixture-studio/calibration", true);
  bool ap = wait(
      [&] {
        return playing(audio) && blocks.load() > 5 &&
               obs_source_get_width(audio) == 0;
      },
      18000);
  blog(LOG_INFO,
       "SM_PAGES_STATE audio state=%d width=%u blocks=%d time=%lld status=%s",
       obs_source_media_get_state(audio), obs_source_get_width(audio),
       blocks.load(), (long long)obs_source_media_get_time(audio),
       qPrintable(status->text()));
  check("real-audio-only", ap);
  if (ap) {
    submit("https://fixture-studio.bandcamp.com/track/audio-plate", false);
    submit("https://www.youtube.com/watch?v=smDemo00004", false);
    check("audio-queue", wait([&] { return list->count() == 2; }, 6000));
    QTest::qWait(1700);
    check("audio-artwork", !thumb->pixmap().isNull());
    shot(dock, "audio-dock");
    shot(mainwin, "audio-mixer");
    check("audio-properties", propertyShot(audio, "audio-properties"));
    auto *setup = dock->findChild<QAction *>("media-engine-setup");
    check("engine-setup-action", setup != nullptr);
    if (setup) {
      setup->trigger();
      QTest::qWait(500);
      auto *p = dock->findChild<QWidget *>("media-engine-setup-panel");
      check("engine-panel", p && p->isVisible());
      shot(dock, "engine-setup");
    }
  }
  obs_source_remove_audio_capture_callback(audio, audioCapture, &blocks);
  check("no-live-output",
        !obs_frontend_streaming_active() && !obs_frontend_recording_active());
  check("shot-count", shots == 10);
  QFile receipt(output + "/receipt.txt");
  if (receipt.open(QIODevice::WriteOnly))
    receipt.write(fails ? "FAIL\n" : "PASS\n");
  obs_source_release(video);
  obs_source_release(audio);
  obs_source_release(s);
  QTimer::singleShot(200, mainwin, &QMainWindow::close);
}
static void event(obs_frontend_event e, void *) {
  if (e == OBS_FRONTEND_EVENT_FINISHED_LOADING)
    QTimer::singleShot(1700, qApp, run);
  else if (e == OBS_FRONTEND_EVENT_EXIT)
    obs_frontend_remove_event_callback(event, nullptr);
}
bool obs_module_load() {
  obs_frontend_add_event_callback(event, nullptr);
  return true;
}
void obs_module_unload() {}
