#include "media-dock.hpp"
#include "mingcute-icons.hpp"
#include "preview-frame.hpp"
#include "runtime-update.hpp"
#include <QAction>
#include <QApplication>
#include <QDebug>
#include <QElapsedTimer>
#include <QEventLoop>
#include <QFileInfo>
#include <QFile>
#include <QDir>
#include <QPushButton>
#include <QComboBox>
#include <QMessageBox>
#include <QMenu>
#include <QCryptographicHash>
#include <QAbstractButton>
#include <QFont>
#include <QImage>
#include <QLabel>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTemporaryDir>
#include <QTimer>
#include <QToolButton>
#include <cstdio>
#include <cstdlib>
#include <memory>
#include <obs.h>
static void check(bool ok, const char *msg) {
  if (!ok) {
    qCritical() << msg;
    std::exit(1);
  }
}
struct MediaControlFixture {
  obs_media_state state = OBS_MEDIA_STATE_PLAYING;
  int pauses = 0, resumes = 0;
};
static void settle() {
  QEventLoop loop;
  QTimer::singleShot(50, &loop, &QEventLoop::quit);
  loop.exec();
}
static QColor pixel(QToolButton *b) {
  return b->icon().pixmap(16, 16, QIcon::Normal).toImage().pixelColor(8, 8);
}
int main(int argc, char **argv) {
  // Windows Qt can route messages to the debugger instead of the
  // CTest console. Make startup and failure output visible on every host.
  qInstallMessageHandler(
      [](QtMsgType, const QMessageLogContext &, const QString &msg) {
        fprintf(stderr, "%s\n", qPrintable(msg));
        fflush(stderr);
      });
  fprintf(stderr, "dock-theme-test: starting QApplication\n");
  fflush(stderr);
  QApplication app(argc, argv);
  qInfo() << "dock-theme-test: platform" << app.platformName();
  check(previewSize(1920, 1080) == QSize(320, 180), "landscape preview");
  check(previewSize(1080, 1920) == QSize(101, 180), "portrait preview");
  check(previewSize(0, 1080).isEmpty(), "invalid source dimensions");
  QByteArray padded(32, 0);
  padded[0] = char(255);
  padded[16 + 1] = char(255);
  auto captured = copyPreviewFrame(
      reinterpret_cast<const uint8_t *>(padded.constData()), 16, QSize(2, 2));
  check(!captured.isNull() && captured.pixelColor(0, 0) == QColor(Qt::red) &&
            captured.pixelColor(0, 1) == QColor(Qt::green),
        "RGBA staging stride and color");
  check(copyPreviewFrame(reinterpret_cast<const uint8_t *>(padded.constData()),
                         4, QSize(2, 2))
            .isNull(),
        "reject invalid stride");
  check(decodePreviewFrame(QByteArray(15, 0).toBase64(), 2, 2).isNull(),
        "reject malformed payload");
  check(decodePreviewFrame(QByteArray(16, 0).toBase64(), 321, 2).isNull(),
        "reject oversized preview");
  auto decoded = decodePreviewFrame(
      QByteArray(reinterpret_cast<const char *>(captured.constBits()),
                 captured.sizeInBytes())
          .toBase64(),
      2, 2);
  check(decoded == captured, "preview round trip");
  QTemporaryDir tmp;
  check(tmp.isValid(), "temporary test directory");
  check(obs_startup("en-US", qPrintable(tmp.path()), nullptr), "OBS startup");
  QImage red(16, 16, QImage::Format_ARGB32);
  red.fill(Qt::red);
  check(red.save(tmp.filePath("red.png")), "red icon");
  QImage blue(16, 16, QImage::Format_ARGB32);
  blue.fill(Qt::blue);
  check(blue.save(tmp.filePath("blue.png")), "blue icon");
  auto css = [&](const QString &name) {
    return QString(".icon-media-play, .icon-media-next, .icon-trash { "
                   "qproperty-icon: url(%1); }")
        .arg(tmp.filePath(name));
  };
  app.setStyleSheet(css("red.png"));
  auto bundle = qEnvironmentVariable("SMOKE_UPDATE_BUNDLE");
  auto managed = qEnvironmentVariable("SMOKE_UPDATE_MANAGED");
  std::unique_ptr<QWidget> dock(createMediaDockWidget(bundle, managed));
  dock->resize(360, 430);
  dock->show();
  settle();
  auto next = dock->findChild<QToolButton *>("media-next");
  auto remove = dock->findChild<QToolButton *>("media-queue-remove");
  auto play = dock->findChild<QToolButton *>("media-play");
  auto thumb = dock->findChild<QLabel *>("media-thumbnail");
  check(next && remove && thumb, "existing controls");
  check(next->property("class").toString() == "icon-media-next" &&
            remove->property("class").toString() == "icon-trash",
        "native OBS icon classes");
  check(play && pixel(play) == QColor(Qt::red) &&
            pixel(next) == QColor(Qt::red),
        "initial theme icons");
  app.setStyleSheet(css("blue.png"));
  settle();
  check(pixel(play) == QColor(Qt::blue) && pixel(next) == QColor(Qt::blue) &&
            pixel(remove) == QColor(Qt::blue),
        "live theme switch refreshes all icons");
  app.setStyleSheet({});
  settle();
  const auto expected = streaming_media_dockicons::mingcute("icon-media-next", next->palette().color(QPalette::ButtonText),
                                           std::max(12, next->iconSize().width()), next->devicePixelRatioF());
  check(!expected.isNull() && !next->icon().isNull() &&
            next->icon().pixmap(next->iconSize()).toImage() == QIcon(expected).pixmap(next->iconSize()).toImage(),
        "missing theme icon uses exact bundled Mingcute fallback");
  check(dock->findChild<QToolButton *>("media-engine-menu")->property("class").toString()=="icon-gear",
        "engine settings use the theme gear");
  check(dock->findChild<QToolButton *>("media-import-cancel")->property("class").toString()=="icon-close",
        "cancel uses the theme close icon");
  // At compact density an inherited radius exceeding the painted
  // rectangle degenerates into square corners in Qt's stylesheet engine.
  app.setStyleSheet("QToolButton { background:#c05090; border:1px solid #c05090; border-radius:14px; margin:1px; padding:1px; } QToolButton:disabled { background:#c05090; border-color:#c05090; }");
  settle();
  for (auto *button : {next,remove,dock->findChild<QToolButton *>("media-engine-menu")}) {
    check(button,"compact control exists");
    button->setFixedSize(24,24);
    for (bool enabled : {true,false}) {
      button->setEnabled(enabled);
      settle();
      QImage im(button->size(),QImage::Format_ARGB32_Premultiplied);im.fill(Qt::transparent);
      button->render(&im,QPoint(),QRegion(),QWidget::DrawChildren);
      auto face=[](const QColor &c){return c.red()>160&&c.green()<120&&c.blue()>90;};
      check(face(im.pixelColor(12,3)),"compact button face preserved");
      check(!face(im.pixelColor(2,2))&&!face(im.pixelColor(21,2)),"compact button has rounded corners");
    }
    button->setMinimumSize(0,0);button->setMaximumSize(QWIDGETSIZE_MAX,QWIDGETSIZE_MAX);
  }
  app.setStyleSheet({});
  settle();
  auto previous = thumb->width();
  QFont larger = app.font();
  larger.setPixelSize(24);
  app.setFont(larger);
  settle();
  check(thumb->width() > previous, "thumbnail responds to font metrics");
  const auto widePreview = thumb->width();
  // Simulate the actual width assigned by the OBS dock host rather than
  // relying on a top-level QPA window's platform-specific size hints.
  dock->setFixedWidth(240);
  settle();
  check(dock->width() == 240 && thumb->width() <= 80 &&
            thumb->width() < widePreview,
        "compact thumbnail fits narrow dock");
  if (!runtimeUpdateBase(bundle, managed).isEmpty()) {
    const auto base = runtimeUpdateBase(bundle, managed);
    const auto updateRoot = runtimeUpdateRoot(bundle, managed);
    auto engine = dock->findChild<QLabel *>("media-engine-status");
    auto update = dock->findChild<QAction *>("media-engine-check");
    auto reset = dock->findChild<QAction *>("media-engine-reset");
    auto menu = dock->findChild<QToolButton *>("media-engine-menu");
    check(engine && update && reset && menu, "engine controls available");
    auto wait = [&] {
      QElapsedTimer elapsed;
      elapsed.start();
      while (!menu->isEnabled() && elapsed.elapsed() < 150000)
        settle();
      qInfo().noquote() << "ENGINE_RESULT" << engine->text();
      check(menu->isEnabled(), "worker finished");
    };
    update->trigger();
    wait();
    check(engine->text().startsWith("Updated"),
          "official release downloaded and activated");
    auto version = activeRuntimeVersion(updateRoot);
    auto path = preferredRuntimeExecutable(base, updateRoot);
    check(!version.isEmpty() && QFileInfo(path).isExecutable(),
          "managed extractor selected");
    update->trigger();
    wait();
    check(engine->text().startsWith("Media engine up to date"),
          "second check is a no-op");
    reset->trigger();
    check(activeRuntimeVersion(updateRoot).isEmpty() && QFileInfo(path).exists(),
          "rollback preserves immutable file");
    qInfo().noquote() << "ENGINE_ROLLBACK" << engine->text();
    update->trigger();
    // Destroy during an explicit update; worker cancellation must be safe.
    dock.reset();
  }
  dock.reset();
  // Exercise the visible setup path with a deliberately incomplete manual
  // pair. Opening setup explicitly also works when a system engine exists.
  const auto setupRoot = tmp.filePath("manual-setup");
  const auto manual = QDir(setupRoot).filePath("manual");
  check(QDir().mkpath(manual), "setup directory");
  dock.reset(createMediaDockWidget({}, setupRoot));
  dock->show();
  settle();
  auto setupAction = dock->findChild<QAction *>("media-engine-setup");
  auto setupPanel = dock->findChild<QWidget *>("media-engine-setup-panel");
  auto setupStatus = dock->findChild<QLabel *>("media-engine-setup-status");
  auto setupRefresh = dock->findChild<QPushButton *>("media-engine-setup-refresh");
  check(setupAction && setupPanel && setupStatus && setupRefresh,
        "direct engine setup controls");
  setupAction->trigger();
  settle();
  check(setupPanel->isVisible() && setupStatus->text().contains("yt-dlp: Missing") &&
            setupStatus->text().contains("Deno: Missing"),
        "empty manual setup explains both missing executables");
  auto makeExecutable = [&](QString name) {
#ifdef Q_OS_WIN
    name += ".exe";
#endif
    QFile file(QDir(manual).filePath(name));
    check(file.open(QIODevice::WriteOnly), "setup executable fixture");
    file.write("fixture");
    file.close();
#ifndef Q_OS_WIN
    check(file.setPermissions(QFileDevice::ReadOwner | QFileDevice::WriteOwner |
                              QFileDevice::ExeOwner), "setup executable permission");
#endif
  };
  makeExecutable("yt-dlp");
  setupRefresh->click();
  check(setupStatus->text().contains("yt-dlp: Found") &&
            setupStatus->text().contains("Deno: Missing"), "partial pair explained");
  makeExecutable("deno");
  setupRefresh->click();
  check(setupStatus->text().contains("Deno: Found") &&
            dock->findChild<QLabel *>("media-engine-status")->text() == "User-installed engine",
        "complete manual pair selected without restart");
  if(runtimeUpdatesSupported()){
    auto*menu=dock->findChild<QToolButton*>("media-engine-menu")->menu();
    auto*update=dock->findChild<QAction*>("media-engine-check");
    auto*reset=dock->findChild<QAction*>("media-engine-reset");
    check(menu&&update&&reset,"manual update actions");
    QMetaObject::invokeMethod(menu,"aboutToShow",Qt::DirectConnection);
    check(update->isEnabled()&&!reset->isEnabled(),"manual complete pair can update");
    const auto managedRoot=runtimeUpdateRoot({},setupRoot);
    const QByteArray bytes="verified fixture";
    const RuntimeRelease release{"2026.12.1",QCryptographicHash::hash(bytes,QCryptographicHash::Sha256).toHex(),bytes.size(),{}};
    check(installVerifiedRuntime(managedRoot,release,bytes),"fixture managed activation");
    QMetaObject::invokeMethod(menu,"aboutToShow",Qt::DirectConnection);
    check(reset->isEnabled()&&dock->findChild<QLabel*>("media-engine-status")->text()=="Updated · 2026.12.1","manual updated status");
    const auto active=activeRuntimeExecutable(managedRoot);
    reset->trigger();
    check(activeRuntimeVersion(managedRoot).isEmpty()&&QFileInfo::exists(active)&&dock->findChild<QLabel*>("media-engine-status")->text()=="User-installed engine","manual UI rollback retains bytes");
  }
  dock.reset();
  // Use actual dock clicks and a controllable OBS source. Two clicks in
  // one polling interval must not send the same pause command twice.
  obs_source_info info{};
  info.id = "streaming_media_youtube";
  info.type = OBS_SOURCE_TYPE_INPUT;
  info.output_flags = OBS_SOURCE_CONTROLLABLE_MEDIA;
  info.get_name = [](void *) { return "Media control fixture"; };
  info.create = [](obs_data_t *, obs_source_t *) -> void * {
    return new MediaControlFixture;
  };
  info.destroy = [](void *p) { delete static_cast<MediaControlFixture *>(p); };
  info.media_get_state = [](void *p) {
    return static_cast<MediaControlFixture *>(p)->state;
  };
  info.media_play_pause = [](void *p, bool pause) {
    auto &f = *static_cast<MediaControlFixture *>(p);
    if (pause)
      ++f.pauses;
    else
      ++f.resumes;
    f.state = pause ? OBS_MEDIA_STATE_PAUSED : OBS_MEDIA_STATE_PLAYING;
  };
  obs_register_source(&info);
  info.id = "streaming_media_audio";
  obs_register_source(&info);
  auto *scene = obs_scene_create("Dock creation scene");
  auto *otherScene = obs_scene_create("Unrelated scene");
  check(scene && otherScene, "create isolated scenes");
  obs_source_t *target = nullptr;
  bool liveOutput = false;
  dock.reset(createMediaDockWidget({}, {}, [&] {
    return obs_source_get_ref(target);
  }, [&] { return liveOutput; }));
  dock->show();
  settle();
  auto *addMedia = dock->findChild<QAction *>("media-add-video-source");
  auto *addAudio = dock->findChild<QAction *>("media-add-audio-source");
  auto *picker = dock->findChild<QComboBox *>("media-source-picker");
  auto *notice = dock->findChild<QLabel *>("media-source-add-status");
  check(addMedia && addAudio && picker && notice, "direct creation controls");
  addMedia->trigger();
  check(picker->count() == 0 && notice->text().contains("scene", Qt::CaseInsensitive),
        "missing scene refuses creation with actionable notice");
  target = obs_scene_get_source(scene);
  addMedia->trigger();
  check(picker->count() == 1 && picker->currentText() == "Streaming Media",
        "video added and selected immediately");
  auto *video = obs_scene_find_source(scene, "Streaming Media");
  check(video && QString::fromUtf8(obs_source_get_unversioned_id(obs_sceneitem_get_source(video))) ==
                  "streaming_media_youtube", "actual video item in destination");
  check(!obs_scene_find_source(otherScene, "Streaming Media"), "other scene untouched");
  addAudio->trigger();
  check(picker->count() == 2 && picker->currentText() == "Streaming Audio" &&
        obs_scene_find_source(scene, "Streaming Audio"), "audio added and selected");
  addMedia->trigger();
  check(picker->count() == 3 && picker->currentText() == "Streaming Media 2" &&
        obs_scene_find_source(scene, "Streaming Media 2"), "unique source names");
  liveOutput = true;
  auto respond = [&](QMessageBox::StandardButton answer, bool changeScene = false) {
    QTimer::singleShot(0, [&target, otherScene, answer, changeScene] {
      auto *dialog = qobject_cast<QMessageBox *>(QApplication::activeModalWidget());
      check(dialog, "live confirmation visible");
      if (changeScene)
        target = obs_scene_get_source(otherScene);
      dialog->button(answer)->click();
    });
  };
  respond(QMessageBox::No);
  addAudio->trigger();
  check(picker->count() == 3 && !obs_scene_find_source(scene, "Streaming Audio 2"),
        "declining live confirmation creates nothing");
  respond(QMessageBox::Yes, true);
  addAudio->trigger();
  check(picker->count() == 3 && !obs_scene_find_source(otherScene, "Streaming Audio 2") &&
            notice->text().contains("changed"), "scene change while confirming refuses");
  target = obs_scene_get_source(scene);
  respond(QMessageBox::Yes);
  addAudio->trigger();
  check(picker->count() == 4 && obs_scene_find_source(scene, "Streaming Audio 2"),
        "confirmed live add creates exactly one source");
  dock.reset();
  for (const char *name : {"Streaming Media", "Streaming Audio", "Streaming Media 2",
                           "Streaming Audio 2"})
    obs_sceneitem_remove(obs_scene_find_source(scene, name));
  obs_scene_release(scene);
  obs_scene_release(otherScene);
  obs_wait_for_destroy_queue();
  info.id = "streaming_media_youtube";
  auto *fixture =
      obs_source_create(info.id, "Control fixture", nullptr, nullptr);
  check(fixture, "create controllable fixture");
  struct PollFixture {
    int legacy = 0, calls = 0, full = 0, delta = 0;
    int64_t revision = 1;
    QString title = "Snapshot title", author = "Snapshot author";
    bool valid = true;
  } poll;
  auto *proc = obs_source_get_proc_handler(fixture);
  proc_handler_add(proc, "void streaming_media_status(out string title, out string error, out int width, out int height)",
    [](void *data,calldata_t *c) {
      ++static_cast<PollFixture *>(data)->legacy;
      calldata_set_string(c,"title","Legacy title");
    }, &poll);

  dock.reset(createMediaDockWidget({}, {}));
  dock->show();
  auto *control = dock->findChild<QToolButton *>("media-play");
  check(control && control->isEnabled(), "play enabled for fixture");
  check(poll.legacy>0&&dock->findChild<QLabel*>("media-title")->text()=="Legacy title",
        "legacy status fallback when snapshot absent");

  control->click();
  check(control->toolTip() == "Play", "first click shows pending pause");
  control->click();
  check(control->toolTip() == "Pause", "second click shows pending resume");
  // This headless fixture does not start OBS's video thread; real queued
  // callbacks are covered by the live smoke test.

  dock.reset();
  proc_handler_add(proc,
      "void streaming_media_snapshot_v1(int seenRev, out int rev, out bool full, "
      "out string url, out string queue, out string title, out string error, "
      "out string info, out bool autoAdvance, out int repeatMode, out int width, "
      "out int height, out string phase, out int sampleAgeMs, out int progressAgeMs, "
      "out int recoveryAttempts, out int episodes, out int observedMs, "
      "out int currentMs, out int queuedUs, out int overflowDrops)",
      [](void *data,calldata_t *c) {
        auto &f=*static_cast<PollFixture *>(data);
        ++f.calls;
        if(!f.valid){calldata_set_int(c,"rev",0);return;}
        const bool full=calldata_int(c,"seenRev")!=f.revision;
        calldata_set_int(c,"rev",f.revision);calldata_set_bool(c,"full",full);
        if(full){
          ++f.full;
          calldata_set_string(c,"url","");calldata_set_string(c,"queue","[]");
          calldata_set_string(c,"title",qPrintable(f.title));
          calldata_set_string(c,"error","");
          auto json=QJsonDocument(QJsonObject{{"author",f.author}}).toJson(QJsonDocument::Compact);
          calldata_set_string(c,"info",json.constData());
          calldata_set_int(c,"repeatMode",2);
        }else ++f.delta;
        calldata_set_string(c,"phase","clock_stalled");
        calldata_set_int(c,"sampleAgeMs",25);
        calldata_set_int(c,"progressAgeMs",6000);
        calldata_set_int(c,"episodes",1);
        calldata_set_int(c,"observedMs",300);
        calldata_set_int(c,"currentMs",-1);
        calldata_set_int(c,"queuedUs",4000);
      }, &poll);
  const auto legacyCount=poll.legacy;
  dock.reset(createMediaDockWidget({}, {}));
  dock->show();
  auto waitTick=[] {
    QEventLoop loop;QTimer::singleShot(350,&loop,&QEventLoop::quit);loop.exec();
  };
  waitTick();waitTick();
  auto *name=dock->findChild<QLabel*>("media-title");
  auto *author=dock->findChild<QLabel*>("media-author");
  auto *status=dock->findChild<QLabel*>("media-status");
  check(poll.full>=1&&poll.delta>=1&&poll.legacy==legacyCount,
        "stable snapshot polling bypasses legacy status");
  check(name->text()=="Snapshot title"&&author->text()=="Snapshot author"&&
        status->text().contains("VOD clock stalled")&&status->toolTip().contains("Queued audio: 4.0 ms")&&
        dock->findChild<QComboBox*>("media-queue-repeat")->currentIndex()==2,
        "full and delta receipt preserve static labels and live health");
  ++poll.revision;poll.title="Changed title";poll.author="Changed author";
  waitTick();
  check(name->text()==poll.title&&author->text()==poll.author,"changed revision refreshes metadata");
  poll.valid=false;waitTick();
  check(name->text()=="Legacy title"&&poll.legacy>legacyCount,"invalid receipt falls back");
  poll.valid=true;waitTick();
  check(name->text()==poll.title,"snapshot restored with forced full receipt");
  fprintf(stderr,"DOCK_SNAPSHOT_PASS calls=%d full=%d delta=%d legacy=%d\n",
      poll.calls,poll.full,poll.delta,poll.legacy-legacyCount);
  dock.reset();
  obs_source_release(fixture);
  obs_wait_for_destroy_queue();
  qInfo() << "dock-theme-test: shutting down OBS";
  obs_shutdown();
  qInfo() << "dock-theme-test: completed";
}
