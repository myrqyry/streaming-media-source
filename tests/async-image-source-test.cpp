#include "async-image-source.hpp"
#include "animation-clock.hpp"
#include "gif-admission.hpp"
#include "thumbnail-assets.hpp"
#include <QBuffer>
#include <graphics/vec4.h>
#include <obs.h>
#include <graphics/graphics.h>
#include <QCoreApplication>
#include <QImage>
#include <QTemporaryDir>
#include <QFile>
#include <chrono>
#include <cmath>
#include <thread>
#include <cstdio>
#include <cstdlib>
static void check(bool ok, const char *what) {
    if (!ok) { fprintf(stderr, "FAIL: %s\n", what); std::exit(1); }
}
template<class F> bool waitFor(F f, int ms=5000) {
    auto until=std::chrono::steady_clock::now()+std::chrono::milliseconds(ms);
    do { if(f())return true; std::this_thread::sleep_for(std::chrono::milliseconds(20)); } while(std::chrono::steady_clock::now()<until);
    return false;
}
static QColor pixel(obs_source_t *src) {
    obs_enter_graphics();
    auto *rt=gs_texrender_create(GS_RGBA,GS_ZS_NONE);
    QColor result;
    if(gs_texrender_begin(rt,8,8)) {
        vec4 clear{}; gs_clear(GS_CLEAR_COLOR,&clear,0,0);
        gs_ortho(0,obs_source_get_width(src),0,obs_source_get_height(src),-100,100);
        obs_source_video_render(src);
        gs_texrender_end(rt);
        auto *stage=gs_stagesurface_create(8,8,GS_RGBA);
        gs_stage_texture(stage,gs_texrender_get_texture(rt));
        uint8_t *data=nullptr; uint32_t stride=0;
        if(gs_stagesurface_map(stage,&data,&stride)){
            auto *p=data+stride*4+16;result=QColor(p[0],p[1],p[2],p[3]);
            gs_stagesurface_unmap(stage);
        }
        gs_stagesurface_destroy(stage);
    }
    gs_texrender_destroy(rt);obs_leave_graphics();return result;
}
int main(int argc,char **argv) {
    QCoreApplication app(argc,argv);
    AnimationClock animationClock;
    double elapsed=0;
    for(int i=0;i<5;++i)elapsed+=animationClock.advance(0.2f);
    check(std::abs(elapsed-1.0)<0.000001&&std::abs(animationClock.debt)<0.000001,
          "200 ms ticks preserve animation time");
    animationClock.advance(5.0f);
    check(animationClock.debt<=0.75,"long stall catch-up stays bounded");
    animationClock.reset();
    QTemporaryDir tmp;
    check(tmp.isValid(),"temporary directory");
    check(obs_startup("en-US",qPrintable(tmp.path()),nullptr),"OBS startup");
    obs_video_info v{};v.graphics_module="libobs-opengl";v.fps_num=30;v.fps_den=1;
    v.base_width=v.base_height=v.output_width=v.output_height=32;v.output_format=VIDEO_FORMAT_RGBA;
    check(obs_reset_video(&v)==OBS_VIDEO_SUCCESS,"OBS graphics");
    registerAsyncImageSource();
    auto path=tmp.filePath("image.png");auto blue=tmp.filePath("blue.png");
    QImage img(8,8,QImage::Format_RGBA8888);img.fill(Qt::red);
    check(img.save(path),"red fixture");img.fill(Qt::blue);check(img.save(blue),"blue fixture");
    auto *settings=obs_data_create();obs_data_set_string(settings,"file",qPrintable(path));
    auto *src=obs_source_create_private("streaming_media_async_image","test",settings);
    check(src,"registered native source");obs_source_inc_showing(src);
    check(waitFor([&]{return obs_source_get_width(src)==8 && pixel(src)==QColor(Qt::red);}),"red GPU pixels");
    QFile invalid(path);check(invalid.open(QIODevice::WriteOnly|QIODevice::Truncate),"replace invalid");invalid.write("bad");invalid.close();
    std::this_thread::sleep_for(std::chrono::milliseconds(1500));
    check(pixel(src)==QColor(Qt::red),"failed decode retains displayed image");
    check(img.save(path),"same-path replacement");
    check(waitFor([&]{return pixel(src)==QColor(Qt::blue);},8000),"same-path refresh recovers");
    obs_data_set_string(settings,"file","");obs_source_update(src,settings);
    check(waitFor([&]{return obs_source_get_width(src)==0;}),"clear");
    obs_data_set_string(settings,"file",qPrintable(blue));obs_data_set_bool(settings,"unload",true);obs_source_update(src,settings);
    check(waitFor([&]{return pixel(src)==QColor(Qt::blue);}),"reload");
    obs_source_dec_showing(src);
    check(waitFor([&]{return obs_source_get_width(src)==0;}),"hidden unload");
    obs_source_inc_showing(src);
    check(waitFor([&]{return pixel(src)==QColor(Qt::blue);}),"show reload");
    QByteArray gif=QByteArray::fromBase64("R0lGODlhAgACAIEAAP8AAAAAAAAAAAAAACH/C05FVFNDQVBFMi4wAwEAAAAh+QQACgAAACwAAAAAAgACAAAIBgABCAQQEAAh+QQBCgABACwAAAAAAgACAIEAgAAAAAAAAAAAAAAIBgABCAQQEAAh+QQBCgABACwAAAAAAgACAIEAAP8AAAAAAAAAAAAIBgABCAQQEAA7");
    auto admission=inspectGif(gif);
    check(admission&&admission->width==2&&admission->height==2&&admission->frames==3&&admitGif(gif),"bounded GIF admission");
    auto oversized=gif;
    auto set16=[&](int offset){oversized[offset]=char(0);oversized[offset+1]=char(16);};
    set16(6);set16(8);
    check(!admitGif(oversized),"reject oversized GIF cache before native decode");
    check(!inspectGif(gif.left(20)),"reject truncated GIF structure");
    auto gifPath=tmp.filePath("animated.gif");QFile gifFile(gifPath);
    check(gifFile.open(QIODevice::WriteOnly)&&gifFile.write(gif)==gif.size(),"animated fixture");gifFile.close();
    obs_data_set_string(settings,"file",qPrintable(gifPath));obs_source_update(src,settings);
    check(waitFor([&]{return obs_source_get_width(src)==2;}),"GIF load");
    bool red=false,green=false;
    check(waitFor([&]{auto c=pixel(src);red=red||c.red()>100;green=green||c.green()>50;return red&&green;}),"GIF frame advancement");
    obs_source_dec_showing(src);obs_source_release(src);obs_data_release(settings);
    QByteArray encoded;QBuffer buffer(&encoded);buffer.open(QIODevice::WriteOnly);check(img.save(&buffer,"PNG"),"thumbnail fixture");
    media::ThumbWorker thumbs(media::decodeThumbJob);
    check(thumbs.request(0,{"old",encoded,QSize(160,90),{}}),"queue old preview");
    check(thumbs.request(0,{"latest",encoded,QSize(160,90),{}}),"queue latest preview");
    check(waitFor([&]{auto r=thumbs.take(0);if(!r)return false;check(r->id=="latest"&&!r->image.isNull()&&r->image.pixelColor(0,0)==QColor(Qt::blue),"newest preview pixels");return true;}),"thumbnail worker result");
    media::CachedPlaylistItem cached;
    const QString id="jNQXAC9IVRw";
    const QString request="https://i.ytimg.com/vi/"+id+"/mqdefault.jpg";
    cached.metadata.details["thumbnail"]="https://i.ytimg.com/vi/"+id+"/maxresdefault.webp";
    check(thumbs.request(1,{id,encoded,QSize(160,90),request}),"queue YouTube thumbnail");
    check(waitFor([&]{auto r=thumbs.take(1);if(!r)return false;cached.completeThumbnail(*r);return true;}),"queue thumbnail decoded");
    check(cached.imageDone&&!cached.image.isNull()&&cached.image.pixelColor(0,0)==QColor(Qt::blue),"YouTube fixed thumbnail accepted despite metadata URL");
    media::CachedPlaylistItem provider;
    provider.metadata.details["thumbnail"]="https://static-cdn.jtvnw.net/new.jpg";
    media::ThumbResult stale{"https://www.twitch.tv/example",img,"https://static-cdn.jtvnw.net/old.jpg"};
    provider.completeThumbnail(stale);
    check(!provider.imageDone&&provider.image.isNull(),"stale provider thumbnail rejected");
    stale.url=provider.metadata.details.value("thumbnail").toString();
    provider.completeThumbnail(stale);
    check(provider.imageDone&&!provider.image.isNull(),"current provider thumbnail accepted");
    cached.generated=true;cached.image.fill(Qt::red);
    media::ThumbResult late{id,img,request};cached.completeThumbnail(late);
    check(cached.image.pixelColor(0,0)==QColor(Qt::red),"generated frame retains priority");
    thumbs.stop();
    obs_shutdown();puts("PASS native asynchronous image source");return 0;
}
