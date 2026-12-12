#include <obs.h>
#include <obs-module.h>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTemporaryDir>
#include <chrono>
#include <thread>
#include <cstdio>
#include <cstdlib>

static void check(bool ok,const char *msg) {
  if(!ok){std::fprintf(stderr,"CORE_QUEUE_FAIL %s\n",msg);std::exit(1);}
}
template<class F> bool waitFor(F f) {
  auto deadline=std::chrono::steady_clock::now()+std::chrono::seconds(4);
  do{
    if(f())return true;
    QCoreApplication::processEvents();
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
  }while(std::chrono::steady_clock::now()<deadline);
  return false;
}
static QJsonObject snapshot(obs_source_t *s) {
  calldata_t c;calldata_init(&c);
  check(proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_queue_status_v1",&c),"snapshot proc");
  auto value=QJsonDocument::fromJson(QByteArray(calldata_string(&c,"json"))).object();
  calldata_free(&c);return value;
}
static bool load(const char *path,const char *data) {
  obs_module_t *m=nullptr;
  return obs_open_module(&m,path,data)==MODULE_SUCCESS&&obs_init_module(m);
}
int main(int argc,char **argv) {
  QCoreApplication app(argc,argv);
  check(argc==4,"module, ffmpeg module and data arguments");
  QTemporaryDir tmp;
  check(tmp.isValid()&&obs_startup("en-US",qPrintable(tmp.path()),nullptr),"OBS startup");
  obs_audio_info ai{48000,SPEAKERS_STEREO};
  check(obs_reset_audio(&ai),"audio");
  obs_video_info v{};
  v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
  v.base_width=v.base_height=v.output_width=v.output_height=32;
  v.output_format=VIDEO_FORMAT_RGBA;
  check(obs_reset_video(&v)==OBS_VIDEO_SUCCESS,"video");
  check(load(argv[2],argv[3])&&load(argv[1],qPrintable(tmp.path())),"modules");
  auto *settings=obs_data_create();
  auto *s=obs_source_create_private("streaming_media_youtube","Core queue regression",settings);
  check(s,"source");
  obs_source_inc_showing(s);
  const auto initial=snapshot(s);
  const QString first="https://www.youtube.com/watch?v=aqz-KE-bpKQ";
  const QString second="https://www.youtube.com/watch?v=jNQXAC9IVRw";
  obs_data_set_string(settings,"queue",qPrintable(QJsonDocument(QJsonArray{first}).toJson(QJsonDocument::Compact)));
  obs_data_set_bool(settings,"auto_advance",true);
  obs_source_update(s,settings);
  QJsonObject changed;
  check(waitFor([&]{changed=snapshot(s);auto q=changed.value("queue").toObject();return q.value("items").toArray()==QJsonArray{first}&&q.value("autoAdvance").toBool();}),"external settings reflected");
  check(changed.value("revision").toString().toULongLong()==initial.value("revision").toString().toULongLong()+1,"revision advances once");
  calldata_t c;calldata_init(&c);
  auto expected=QJsonDocument(changed.value("queue").toObject()).toJson(QJsonDocument::Compact);
  calldata_set_string(&c,"op","append");calldata_set_string(&c,"url",qPrintable(second));
  calldata_set_string(&c,"expected",expected.constData());
  calldata_set_int(&c,"row",-1);calldata_set_int(&c,"target",-1);
  check(proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_queue_v1",&c),"checked command");
  check(QString::fromUtf8(calldata_string(&c,"status"))=="pending","admitted");
  auto id=QString::fromUtf8(calldata_string(&c,"requestId"));calldata_free(&c);
  check(waitFor([&]{
    calldata_t r;calldata_init(&r);calldata_set_string(&r,"requestId",qPrintable(id));
    proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_request_status",&r);
    auto applied=QString::fromUtf8(calldata_string(&r,"status"))=="applied";
    calldata_free(&r);return applied;
  }),"fresh snapshot accepted by checked command");
  auto final=snapshot(s);
  check(final.value("queue").toObject().value("items").toArray()==QJsonArray{first,second},"checked mutation published");
  check(final.value("revision").toString().toULongLong()==changed.value("revision").toString().toULongLong()+1,"checked mutation revision");
  // A rejected URL still changes the requested setting, without
  // launching a provider request. Its snapshot must match command input.
  auto *patch=obs_data_create();
  obs_data_set_string(patch,"url","unsupported");
  obs_source_update(s,patch);
  QJsonObject rejected;
  check(waitFor([&]{rejected=snapshot(s);return rejected.value("queue").toObject().value("current").toString()=="unsupported";}),"external URL setting reflected");
  check(rejected.value("queue").toObject().value("items").toArray()==QJsonArray{first,second},"URL update preserves queue");
  check(rejected.value("revision").toString().toULongLong()==final.value("revision").toString().toULongLong()+1,"URL revision");
  obs_data_set_string(patch,"url","");
  obs_source_update(s,patch);
  obs_data_release(patch);
  check(waitFor([&]{return snapshot(s).value("queue").toObject().value("current").toString().isEmpty();}),"external URL clear reflected");
  // No provider resolution or playback is required for this control test.
  obs_source_dec_showing(s);obs_source_release(s);obs_data_release(settings);
  obs_shutdown();std::puts("CORE_QUEUE_PASS");return 0;
}
