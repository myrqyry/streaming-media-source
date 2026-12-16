#include <obs.h>
#include <obs-module.h>
#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonArray>
#include <QTemporaryDir>
#include <QDir>
#include <QFile>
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
struct DockReceipt {
  qint64 rev;
  bool full;
  QString url,queue,info,error,phase;
  qint64 repeat,age,episodes,queued;
  bool autoplay;
};
static DockReceipt dockSnapshot(obs_source_t *s,qint64 seen=0) {
  calldata_t c;calldata_init(&c);
  calldata_set_int(&c,"seenRev",seen);
  check(proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_snapshot_v1",&c),"unified snapshot proc");
  DockReceipt r{calldata_int(&c,"rev"),calldata_bool(&c,"full"),
    QString::fromUtf8(calldata_string(&c,"url")),QString::fromUtf8(calldata_string(&c,"queue")),
    QString::fromUtf8(calldata_string(&c,"info")),QString::fromUtf8(calldata_string(&c,"error")),
    QString::fromUtf8(calldata_string(&c,"phase")),calldata_int(&c,"repeatMode"),
    calldata_int(&c,"sampleAgeMs"),calldata_int(&c,"episodes"),calldata_int(&c,"queuedUs"),
    calldata_bool(&c,"autoAdvance")};
  calldata_free(&c);return r;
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
  // Isolated synthetic runtime, no provider/network calls. The real plugin
  // invokes the executable and classifies its stderr normally.
  check(QDir().mkpath(tmp.filePath("runtime")),"fixture runtime");
  auto executable=[&](const QString &name,const QByteArray &body){
    QFile f(tmp.filePath("runtime/"+name));
    check(f.open(QIODevice::WriteOnly|QIODevice::NewOnly),"fixture executable");
    check(f.write(body)==body.size(),"fixture bytes");
    f.close();
    check(f.setPermissions(QFileDevice::ReadOwner|QFileDevice::WriteOwner|QFileDevice::ExeOwner),"fixture executable mode");
  };
  executable("deno","#!/bin/sh\nexit 0\n");
  executable("yt-dlp",R"SH(#!/bin/sh
case "$*" in
  *network0001*) echo 'ERROR: HTTP Error 503: Service Unavailable' >&2;;
  *ambiguous01*) echo 'ERROR: Video unavailable' >&2;;
  *slowitem001*) sleep 1; echo 'ERROR: This video is private' >&2;;
  *) echo 'ERROR: This video is private' >&2;;
esac
exit 1
)SH");
  check(load(argv[2],argv[3])&&load(argv[1],qPrintable(tmp.path())),"modules");
  auto *settings=obs_data_create();
  auto *s=obs_source_create_private("streaming_media_youtube","Core queue regression",settings);
  check(s,"source");
  obs_source_inc_showing(s);
  const auto initial=snapshot(s);
  auto chromaStatus=[&](obs_source_t *source,bool requested){
    calldata_t c;calldata_init(&c);
    check(proc_handler_call(obs_source_get_proc_handler(source),"streaming_media_chroma_v1",&c),"chroma status proc");
    check(calldata_bool(&c,"requested")==requested&&!calldata_bool(&c,"selected")&&calldata_int(&c,"frames")==0,"stock decoder fallback");
    calldata_free(&c);
  };
  chromaStatus(s,false);
  auto *chromaSettings=obs_data_create();obs_data_set_bool(chromaSettings,"decoder_chroma",true);
  auto *chroma=obs_source_create_private("streaming_media_youtube","Missing chroma companion",chromaSettings);
  auto *audioChroma=obs_source_create_private("streaming_media_audio","Audio chroma exclusion",chromaSettings);
  check(chroma&&audioChroma,"fallback sources");
  chromaStatus(chroma,true);chromaStatus(audioChroma,false);
  obs_source_release(chroma);obs_source_release(audioChroma);obs_data_release(chromaSettings);

  auto seekActivity=[&]{
    calldata_t c;calldata_init(&c);
    check(proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_seek_activity_v1",&c),"seek activity proc");
    bool active=calldata_bool(&c,"active");calldata_free(&c);return active;
  };
  check(!seekActivity(),"idle source has no seek activity");
  obs_source_media_set_time(s,12000);
  check(!seekActivity(),"rejected idle seek remains inactive");

  auto dockInitial=dockSnapshot(s);
  check(dockInitial.rev>0&&dockInitial.full&&dockInitial.queue=="[]"&&dockInitial.url.isEmpty(),"initial full dock receipt");
  auto unchanged=dockSnapshot(s,dockInitial.rev);
  check(unchanged.rev==dockInitial.rev&&!unchanged.full&&unchanged.queue.isEmpty()&&unchanged.info.isEmpty()&&!unchanged.phase.isEmpty(),"unchanged receipt has only live fields");
  check(dockSnapshot(s,0).full,"forced full refresh");

  const QString first="https://www.youtube.com/watch?v=aqz-KE-bpKQ";
  const QString second="https://www.youtube.com/watch?v=jNQXAC9IVRw";
  obs_data_set_string(settings,"queue",qPrintable(QJsonDocument(QJsonArray{first}).toJson(QJsonDocument::Compact)));
  obs_data_set_bool(settings,"auto_advance",true);
  obs_source_update(s,settings);
  QJsonObject changed;
  check(waitFor([&]{changed=snapshot(s);auto q=changed.value("queue").toObject();return q.value("items").toArray()==QJsonArray{first}&&q.value("autoAdvance").toBool();}),"external settings reflected");
  check(changed.value("revision").toString().toULongLong()==initial.value("revision").toString().toULongLong()+1,"revision advances once");
  DockReceipt dockChanged{};
  check(waitFor([&]{dockChanged=dockSnapshot(s,dockInitial.rev);return dockChanged.full&&dockChanged.autoplay&&QJsonDocument::fromJson(dockChanged.queue.toUtf8()).array()==QJsonArray{first};}),"applied settings advance unified revision");
  check(dockChanged.rev>dockInitial.rev&&!dockSnapshot(s,dockChanged.rev).full,"stable settings skip static payload");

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
  check(waitFor([&]{auto receipt=dockSnapshot(s,0);return receipt.url=="unsupported"&&!receipt.error.isEmpty()&&receipt.phase=="error";}),"error and current selection visible");

  obs_data_set_string(patch,"url","");
  obs_source_update(s,patch);
  obs_data_release(patch);
  check(waitFor([&]{return snapshot(s).value("queue").toObject().value("current").toString().isEmpty();}),"external URL clear reflected");
  auto command=[](obs_source_t *source,const char *op,int target=-1){
    calldata_t c;calldata_init(&c);
    calldata_set_string(&c,"op",op);calldata_set_string(&c,"url","");
    calldata_set_int(&c,"row",-1);calldata_set_int(&c,"target",target);
    check(proc_handler_call(obs_source_get_proc_handler(source),"streaming_media_command",&c),"local queue command");
    calldata_free(&c);
  };
  auto mode=[](obs_source_t *source){
    auto *d=obs_source_get_settings(source);
    const auto value=obs_data_get_int(d,"repeat_mode");obs_data_release(d);return value;
  };
  command(s,"repeat",2);
  check(waitFor([&]{return mode(s)==2;}),"repeat selection persisted on Core source");
  check(snapshot(s).value("queue").toObject().value("items").toArray()==QJsonArray{first,second},"repeat setting leaves queue unchanged");
  command(s,"repeat",0);
  check(waitFor([&]{return mode(s)==0;}),"repeat off persisted");
  auto moderate=[&](const char *op,QString expected={},int row=-1,int target=-1){
    calldata_t c;calldata_init(&c);
    calldata_set_string(&c,"op",op);
    calldata_set_string(&c,"expected",qPrintable(expected));
    calldata_set_int(&c,"row",row);calldata_set_int(&c,"target",target);
    check(proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_moderate_v1",&c),"moderation proc");
    auto status=QString::fromUtf8(calldata_string(&c,"status"));
    auto id=QString::fromUtf8(calldata_string(&c,"requestId"));
    calldata_free(&c);
    if(status=="pending"){
      check(!id.isEmpty(),"moderation receipt");
      check(waitFor([&]{
        calldata_t r;calldata_init(&r);calldata_set_string(&r,"requestId",qPrintable(id));
        proc_handler_call(obs_source_get_proc_handler(s),"streaming_media_request_status",&r);
        status=QString::fromUtf8(calldata_string(&r,"status"));calldata_free(&r);
        return status!="pending";
      }),"moderation receipt completed");
    }
    return status;
  };
  auto enable=[&](bool intake,bool control){
    auto *d=obs_data_create();
    obs_data_set_bool(d,"remote_requests",intake);
    obs_data_set_bool(d,"remote_controls",control);
    obs_source_update(s,d);obs_data_release(d);
  };
  auto expectedItems=[&]{
    return QString::fromUtf8(QJsonDocument(snapshot(s).value("queue").toObject().value("items").toArray()).toJson(QJsonDocument::Compact));
  };
  check(moderate("clear",expectedItems())=="disabled","moderation default off");
  enable(true,false);
  check(moderate("clear",expectedItems())=="disabled","intake alone does not grant moderation");
  enable(false,true);
  check(moderate("clear",expectedItems())=="disabled","intake permission required");
  enable(true,true);
  check(moderate("load")=="invalid","arbitrary operation rejected");
  check(moderate("move",expectedItems(),0,100)=="invalid","invalid target rejected");
  check(moderate("remove","[]",0)=="stale","stale queue rejected");
  check(moderate("move",expectedItems(),0,1)=="applied","reorder applied");
  check(snapshot(s).value("queue").toObject().value("items").toArray()==QJsonArray{second,first},"reordered queue");
  check(moderate("remove",expectedItems(),0)=="applied","remove applied");
  check(moderate("auto_advance_off")=="applied","autoplay off applied");
  check(waitFor([&]{return !snapshot(s).value("queue").toObject().value("autoAdvance").toBool();}),"autoplay off");
  check(moderate("next")=="applied","next applied");
  check(waitFor([&]{auto q=snapshot(s).value("queue").toObject();return q.value("current").toString()==first&&q.value("items").toArray().isEmpty();}),"next dispatched");
  check(moderate("stop")=="applied","stop applied");
  check(waitFor([&]{return obs_source_media_get_state(s)==OBS_MEDIA_STATE_STOPPED;}),"stop dispatched");
  check(moderate("next")=="invalid","empty next rejected");
  check(moderate("play")=="applied","play dispatch");
  check(waitFor([&]{return obs_source_media_get_state(s)==OBS_MEDIA_STATE_ERROR;}),"synthetic extractor reached error after play");
  check(moderate("restart")=="applied","restart dispatch");
  check(waitFor([&]{return obs_source_media_get_state(s)==OBS_MEDIA_STATE_ERROR;}),"synthetic extractor reached error after restart");
  check(moderate("pause")=="applied","pause dispatch");
  check(moderate("stop")=="applied","final stop");

  enable(false,false);
  // Exercise opt-in behavior on real OBS settings, source tick and worker.
  const auto item=[](const char *id){return QString("https://www.youtube.com/watch?v=")+id;};
  const auto bad=item("private0001");
  const auto net=item("network0001");
  const auto ambiguous=item("ambiguous01");
  const auto slow=item("slowitem001");
  auto makeSource=[&](QString url,QJsonArray items,bool optIn,bool autoAdvance){
    auto*d=obs_data_create();
    obs_data_set_string(d,"url",qPrintable(url));
    obs_data_set_string(d,"queue",qPrintable(QJsonDocument(items).toJson(QJsonDocument::Compact)));
    obs_data_set_bool(d,"auto_advance",autoAdvance);
    obs_data_set_bool(d,"skip_unavailable",optIn);
    obs_data_set_bool(d,"auto_recover",false);
    auto*source=obs_source_create_private("streaming_media_youtube","Skip regression",d);
    obs_data_release(d);check(source,"skip fixture source");
    obs_source_inc_showing(source);return source;
  };
  auto release=[](obs_source_t *source){obs_source_dec_showing(source);obs_source_release(source);obs_wait_for_destroy_queue();};
  auto expect=[&](obs_source_t *source,QString url,QJsonArray remaining){
    return waitFor([&]{
      auto q=snapshot(source).value("queue").toObject();
      return q.value("current").toString()==url&&q.value("items").toArray()==remaining&&
        obs_source_media_get_state(source)==OBS_MEDIA_STATE_ERROR;
    });
  };
  for(auto mode:{0,1,2}){
    auto*source=makeSource(mode==2?ambiguous:bad,{net,first},mode!=0,mode!=1);
    check(expect(source,mode==2?ambiguous:bad,{net,first}),"disabled or ambiguous skip preserves queue");
    release(source);
  }
  auto*source=makeSource(bad,{net,first},true,true);
  check(expect(source,net,{first}),"explicit item skipped, network failure preserves remaining queue");
  release(source);
  const auto b2=item("private0002"),b3=item("private0003"),b4=item("private0004");
  source=makeSource(bad,{b2,b3,b4,first,second},true,true);
  check(expect(source,b4,{first,second}),"bounded three consecutive skips");
  obs_source_media_next(source);
  check(expect(source,second,{}),"explicit next resets skip budget");
  release(source);
  source=makeSource(bad,{first},false,false);
  command(source,"repeat",1);
  check(waitFor([&]{return mode(source)==1;}),"repeat-one set");
  check(expect(source,bad,{first}),"repeat one does not loop resolution failure");
  obs_source_media_next(source);
  check(expect(source,first,{}),"manual next bypasses repeat one");
  release(source);
  source=makeSource(bad,{bad,first},true,true);
  check(expect(source,bad,{bad,first}),"duplicate next item not auto-reopened");
  release(source);
  source=makeSource(slow,{first},true,true);
  check(waitFor([&]{return obs_source_media_get_state(source)==OBS_MEDIA_STATE_OPENING;}),"paused source opening");
  obs_source_media_play_pause(source,true);
  check(expect(source,slow,{first}),"pause intent preserves queue");
  release(source);
  source=makeSource(slow,{first},true,true);
  check(waitFor([&]{return obs_source_media_get_state(source)==OBS_MEDIA_STATE_OPENING;}),"slow source opening");
  obs_source_media_stop(source);
  std::this_thread::sleep_for(std::chrono::milliseconds(1400));
  auto q=snapshot(source).value("queue").toObject();
  check(q.value("current").toString()==slow&&q.value("items").toArray()==QJsonArray{first}&&
    obs_source_media_get_state(source)==OBS_MEDIA_STATE_STOPPED,"manual stop preserves queue");
  release(source);
  // OBS Properties can preserve surrounding whitespace in the public URL.
  // Loading or selecting the same logical URL must restart stopped media.
  for (bool paddedSettings : {true, false}) {
    auto *same = makeSource(paddedSettings ? " " + bad + " " : bad,
                            {first}, false, false);
    check(waitFor([&]{return obs_source_media_get_state(same)==OBS_MEDIA_STATE_ERROR;}),
          "same URL fixture resolved");
    obs_source_media_stop(same);
    check(waitFor([&]{return obs_source_media_get_state(same)==OBS_MEDIA_STATE_STOPPED;}),
          "same URL fixture stopped");
    calldata_t load;calldata_init(&load);
    calldata_set_string(&load,"op","load");
    const auto requested = paddedSettings ? bad : " " + bad + " ";
    calldata_set_string(&load,"url",qPrintable(requested));
    calldata_set_int(&load,"row",-1);calldata_set_int(&load,"target",-1);
    check(proc_handler_call(obs_source_get_proc_handler(same),"streaming_media_command",&load),
          "same URL dispatched through local dock command");
    calldata_free(&load);
    check(waitFor([&]{return obs_source_media_get_state(same)==OBS_MEDIA_STATE_ERROR;}),
          "whitespace-equivalent load resolves again after stop");
    check(snapshot(same).value("queue").toObject().value("items").toArray()==QJsonArray{first},
          "same URL reload preserves queue");
    release(same);
  }
  auto *sameNext = makeSource(" " + bad + " ", {bad, first}, false, false);
  check(waitFor([&]{return obs_source_media_get_state(sameNext)==OBS_MEDIA_STATE_ERROR;}),
        "same next fixture resolved");
  obs_source_media_stop(sameNext);
  check(waitFor([&]{return obs_source_media_get_state(sameNext)==OBS_MEDIA_STATE_STOPPED;}),
        "same next fixture stopped");
  obs_source_media_next(sameNext);
  check(expect(sameNext,bad,{first}),"whitespace-equivalent next resolves and consumes only selected item");
  release(sameNext);
  // The native libobs dispatcher owns the transport FIFO. Exercise calls
  // submitted by a worker, with the real graphics thread running.
  auto *transport = makeSource(slow,{first},false,false);
  check(waitFor([&]{return obs_source_media_get_state(transport)==OBS_MEDIA_STATE_OPENING;}),
        "transport fixture opening");
  std::thread controls([&]{
    for(int i=0;i<24;++i){
      obs_source_media_restart(transport);
      obs_source_media_stop(transport);
      std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }
  });
  controls.join();
  check(waitFor([&]{return obs_source_media_get_state(transport)==OBS_MEDIA_STATE_STOPPED;}),
        "cross-thread transport FIFO ends stopped");
  std::this_thread::sleep_for(std::chrono::milliseconds(1200));
  check(obs_source_media_get_state(transport)==OBS_MEDIA_STATE_STOPPED &&
        snapshot(transport).value("queue").toObject().value("items").toArray()==QJsonArray{first},
        "cancelled result cannot revive stopped source or consume queue");
  std::thread restartLast([&]{obs_source_media_stop(transport);obs_source_media_restart(transport);});
  restartLast.join();
  check(expect(transport,slow,{first}),"reverse transport ordering ends in fresh resolution");
  release(transport);
  // Exercise the same unchecked append path the native dock uses. A
  // near-limit queue must survive the next video tick and serialization.
  const QString longUrl=first+"&context="+QString(1900,'x');
  QJsonArray nearLimit;
  for(int i=0;i<51;++i)nearLimit.append(longUrl);
  const auto seed=QJsonDocument(nearLimit).toJson(QJsonDocument::Compact);
  check(seed.size()<100000,"capacity fixture fits");
  auto *largeSettings=obs_data_create();
  obs_data_set_string(largeSettings,"queue",seed.constData());
  auto *large=obs_source_create_private("streaming_media_youtube","Capacity regression",largeSettings);
  obs_data_release(largeSettings);
  check(large,"capacity source");obs_source_inc_showing(large);
  check(snapshot(large).value("queue").toObject().value("items").toArray()==nearLimit,"capacity fixture loaded");
  calldata_t append;calldata_init(&append);
  calldata_set_string(&append,"op","append");calldata_set_string(&append,"url",qPrintable(longUrl));
  calldata_set_int(&append,"row",-1);calldata_set_int(&append,"target",-1);
  check(proc_handler_call(obs_source_get_proc_handler(large),"streaming_media_command",&append),"capacity append command");
  calldata_free(&append);
  command(large,"repeat",2);
  check(waitFor([&]{return mode(large)==2;}),"capacity append processed");
  auto *largeSaved=obs_save_source(large);
  auto *largeData=obs_data_get_obj(largeSaved,"settings");
  check(largeData&&QJsonDocument::fromJson(QByteArray(obs_data_get_string(largeData,"queue"))).array()==nearLimit,"overfull append preserves serialized queue");
  obs_data_release(largeData);obs_data_release(largeSaved);
  check(snapshot(large).value("queue").toObject().value("items").toArray()==nearLimit,"overfull append preserves native snapshot");
  release(large);
  // No provider resolution or playback is required for this control test.
  obs_source_dec_showing(s);obs_source_release(s);obs_data_release(settings);
  obs_shutdown();std::puts("CORE_QUEUE_PASS");return 0;
}
