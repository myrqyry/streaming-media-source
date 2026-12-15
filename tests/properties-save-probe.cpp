#include "resume-bookmark.hpp"
#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.hpp>
#include <QApplication>
#include <QDialog>
#include <QPointer>
#include <QMessageBox>
#include <QTimer>
#include <QEventLoop>
#include <QDialogButtonBox>
#include <QComboBox>
#include <QPushButton>
OBS_DECLARE_MODULE()
OBS_MODULE_USE_DEFAULT_LOCALE("properties-save-probe","en-US")
namespace {
int failures=0;
void check(const char *name,bool ok){blog(ok?LOG_INFO:LOG_ERROR,"SM_PROP %s=%d",name,ok);if(!ok)++failures;}
void wait(int ms){QEventLoop loop;QTimer::singleShot(ms,&loop,&QEventLoop::quit);loop.exec();}
QDialog *properties(){
 for(auto*w:QApplication::topLevelWidgets())if(w->isVisible()&&w->inherits("OBSBasicProperties"))return qobject_cast<QDialog*>(w);
 return nullptr;
}
QString settings(obs_source_t *s){OBSDataAutoRelease d=obs_source_get_settings(s);return QString::fromUtf8(obs_data_get_json(d));}
void run(){
 auto *scene=obs_frontend_get_current_scene();
 auto *s=obs_source_create("streaming_media_youtube","Property save fixture",nullptr,nullptr);
 if(!s||!scene){check("source",false);if(s)obs_source_release(s);if(scene)obs_source_release(scene);return;}
 obs_scene_add(obs_scene_from_source(scene),s);
 obs_frontend_open_source_properties(s);wait(450);
 QPointer<QDialog> dialog=properties();
 check("opened",bool(dialog));
 const auto before=settings(s);
 // This is the native scene serialization path, not a direct settings edit.
 OBSDataAutoRelease saved=obs_save_source(s);
 check("settings_unchanged",settings(s)==before);
 OBSDataAutoRelease priv=obs_data_get_obj(saved,"private_settings");
 check("bookmark_private",priv&&obs_data_has_user_value(priv,"resume_bookmark"));
 bool prompt=false;
 QTimer timer;
 QObject::connect(&timer,&QTimer::timeout,[&]{for(auto*w:QApplication::topLevelWidgets())
  if(auto*b=qobject_cast<QMessageBox*>(w);b&&b->isVisible()){
   prompt=true;if(auto*c=b->button(QMessageBox::Discard))c->click();else b->reject();
  }});
 timer.start(20);
 if(dialog)dialog->close();wait(250);
 check("clean_close",!prompt&&!properties());
 obs_frontend_open_source_properties(s);wait(250);
 dialog=properties();
 bool edited=false;
 if(dialog)for(auto *combo:dialog->findChildren<QComboBox*>()){
  const int index=combo->findData(720);
  if(index>=0&&combo->findData(1080)>=0){combo->setCurrentIndex(index);edited=true;break;}
 }
 check("native_edit",edited);
 prompt=false;if(dialog)dialog->close();wait(250);
 check("real_change_prompts",prompt&&!properties());timer.stop();
 // Restore a legacy stopped bookmark without doing any network playback.
 const QString uuid="72bfdd7b-c2ee-4cff-8a23-8ea247fd81bc",url="https://www.youtube.com/watch?v=aqz-KE-bpKQ";
 OBSDataAutoRelease entry=obs_data_create(),old=obs_data_create();
 obs_data_set_string(entry,"id","streaming_media_youtube");
 obs_data_set_string(entry,"name","Legacy bookmark fixture");
 obs_data_set_string(entry,"uuid",qPrintable(uuid));
 obs_data_set_string(old,"url",qPrintable(url));
 obs_data_set_string(old,"resume_bookmark",qPrintable(encodeResume(uuid,url,{ResumeMode::Stopped,0})));
 obs_data_set_obj(entry,"settings",old);
 auto *legacy=obs_load_source(entry);
 if(legacy)obs_source_load(legacy);
 OBSDataAutoRelease legacySave=legacy?obs_save_source(legacy):nullptr;
 OBSDataAutoRelease legacyPrivate=legacySave?obs_data_get_obj(legacySave,"private_settings"):nullptr;
 auto value=legacyPrivate?decodeResume(QString::fromUtf8(obs_data_get_string(legacyPrivate,"resume_bookmark")),uuid,url):std::nullopt;
 check("legacy_stopped_migrates",legacy&&value&&value->mode==ResumeMode::Stopped&&obs_source_media_get_state(legacy)==OBS_MEDIA_STATE_STOPPED&&!settings(legacy).contains("resume_bookmark"));
 if(legacy)obs_source_release(legacy);
 if(legacySave){
  // Reopen the serialized source only after its old UUID is released.
  obs_wait_for_destroy_queue();
  auto *restored=obs_load_source(legacySave);if(restored)obs_source_load(restored);
  check("private_stopped_restores",restored&&obs_source_media_get_state(restored)==OBS_MEDIA_STATE_STOPPED);
  if(restored)obs_source_release(restored);
 }else check("private_stopped_restores",false);
 // A private paused bookmark must supersede initial creation state,
 // and a later transport-only save must not dirty the native editor.
 const QString pausedId="ef028b92-1a75-4f38-9d6c-890e0459ff91";
 OBSDataAutoRelease pausedEntry=obs_data_create(),pausedSettings=obs_data_create(),pausedPrivate=obs_data_create();
 obs_data_set_string(pausedEntry,"id","streaming_media_youtube");
 obs_data_set_string(pausedEntry,"uuid",qPrintable(pausedId));
 obs_data_set_string(pausedEntry,"name","Private paused bookmark fixture");
 obs_data_set_string(pausedSettings,"url",qPrintable(url));
 obs_data_set_bool(pausedSettings,"auto_recover",false);
 obs_data_set_string(pausedPrivate,"resume_bookmark",qPrintable(encodeResume(pausedId,url,{ResumeMode::Paused,42000})));
 obs_data_set_obj(pausedEntry,"settings",pausedSettings);
 obs_data_set_obj(pausedEntry,"private_settings",pausedPrivate);
 auto *paused=obs_load_source(pausedEntry);
 if(paused)obs_source_load(paused);
 OBSDataAutoRelease pausedSaved=paused?obs_save_source(paused):nullptr;
 OBSDataAutoRelease pausedState=pausedSaved?obs_data_get_obj(pausedSaved,"private_settings"):nullptr;
 auto pausedValue=pausedState?decodeResume(QString::fromUtf8(obs_data_get_string(pausedState,"resume_bookmark")),pausedId,url):std::nullopt;
 check("private_paused_state_restores",pausedValue&&pausedValue->mode==ResumeMode::Paused&&pausedValue->position==42000);
 if(paused){
  auto *pausedItem=obs_scene_add(obs_scene_from_source(scene),paused);
  wait(250);
  obs_frontend_open_source_properties(paused);wait(250);
  dialog=properties();const auto prior=settings(paused);
  obs_source_media_stop(paused);
  // OBS queues transport commands for the source tick.
  for(int n=0;n<40&&obs_source_media_get_state(paused)!=OBS_MEDIA_STATE_STOPPED;++n)wait(25);
  OBSDataAutoRelease stopped=obs_save_source(paused);
  OBSDataAutoRelease stoppedState=obs_data_get_obj(stopped,"private_settings");
  auto stopValue=stoppedState?decodeResume(QString::fromUtf8(obs_data_get_string(stoppedState,"resume_bookmark")),pausedId,url):std::nullopt;
  blog(LOG_INFO,"SM_TRANSPORT dialog=%d unchanged=%d bookmark=%d stopped=%d",bool(dialog),settings(paused)==prior,bool(stopValue),stopValue&&stopValue->mode==ResumeMode::Stopped);
  check("transport_save_keeps_settings",dialog&&settings(paused)==prior&&stopValue&&stopValue->mode==ResumeMode::Stopped);
  prompt=false;timer.start(20);if(dialog)dialog->close();wait(250);timer.stop();
  check("transport_save_clean_close",!prompt&&!properties());
  if(pausedItem)obs_sceneitem_remove(pausedItem);
  obs_source_release(paused);
 }else {check("transport_save_keeps_settings",false);check("transport_save_clean_close",false);}
 obs_source_release(s);obs_source_release(scene);
 blog(LOG_INFO,"SM_PROP done failures=%d",failures);
 static_cast<QWidget*>(obs_frontend_get_main_window())->close();
}
void event(enum obs_frontend_event e,void*){if(e==OBS_FRONTEND_EVENT_FINISHED_LOADING)QTimer::singleShot(300,qApp,run);}
}
bool obs_module_load(){obs_frontend_add_event_callback(event,nullptr);return true;}
void obs_module_unload(){obs_frontend_remove_event_callback(event,nullptr);}
