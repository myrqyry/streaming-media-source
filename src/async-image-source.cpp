#include "async-image-source.hpp"
#include "animation-clock.hpp"
#include "gif-admission.hpp"
#include "runtime/asset-worker.hpp"
#include <obs-module.h>
#include <obs-config.h>
#include <graphics/image-file.h>
#include <QFile>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <memory>
#include <string>
#include <algorithm>
#ifdef _WIN32
#include <objbase.h>
#endif

namespace {
using Clock=std::chrono::steady_clock;
using namespace std::chrono_literals;
struct Graphics {
    Graphics(){obs_enter_graphics();}
    ~Graphics(){obs_leave_graphics();}
};
#ifdef _WIN32
struct ComApartment {
    HRESULT status=CoInitializeEx(nullptr,COINIT_MULTITHREADED);
    bool ok=SUCCEEDED(status)||status==RPC_E_CHANGED_MODE;
    ~ComApartment(){if(SUCCEEDED(status))CoUninitialize();}
};
#endif
struct NativeImage {
#if LIBOBS_API_MAJOR_VER >= 33
    gs_image_file_ex_t image{};
    auto &base(){return image;}
    void decode(const char *p, bool linear){gs_image_file_ex_init(&image,p,linear?GS_IMAGE_ALPHA_PREMULTIPLY_SRGB:GS_IMAGE_ALPHA_PREMULTIPLY);}
    void upload(){gs_image_file_ex_init_texture(&image);}
    void advance(uint64_t ns){if(gs_image_file_ex_tick(&image,ns))gs_image_file_ex_update_texture(&image);}
    void release(){bool enter=!base().texture;if(enter)obs_enter_graphics();gs_image_file_ex_free(&image);if(enter)obs_leave_graphics();}
    uint64_t memory(){return image.mem_usage;}
#else
    gs_image_file4_t image{};
    auto &base(){return image.image3.image2.image;}
    void decode(const char *p, bool linear){gs_image_file4_init(&image,p,linear?GS_IMAGE_ALPHA_PREMULTIPLY_SRGB:GS_IMAGE_ALPHA_PREMULTIPLY);}
    void upload(){gs_image_file4_init_texture(&image);}
    void advance(uint64_t ns){if(gs_image_file4_tick(&image,ns))gs_image_file4_update_texture(&image);}
    void release(){bool enter=!base().texture;if(enter)obs_enter_graphics();gs_image_file4_free(&image);if(enter)obs_leave_graphics();}
    uint64_t memory(){return image.image3.image2.mem_usage;}
#endif
    ~NativeImage(){release();}
};
struct Stamp {
    std::filesystem::file_time_type time;
    uintmax_t size;
    bool operator==(const Stamp &s)const{return time==s.time&&size==s.size;}
};
struct Job {std::string path;bool linear;std::optional<Stamp> previous;};
struct Result {std::unique_ptr<NativeImage> asset;std::optional<Stamp> stamp;bool unchanged=false;};
std::optional<Result> decode(const Job &j) {
#ifdef _WIN32
    ComApartment com;
    if(!com.ok)return Result{};
#endif
    try {
        std::error_code ec;
        auto path=std::filesystem::u8path(j.path);
        if(!std::filesystem::is_regular_file(path,ec)||ec)return Result{};
        auto size=std::filesystem::file_size(path,ec);
        if(ec||!size||size>64ull*1024*1024)return Result{};
        auto time=std::filesystem::last_write_time(path,ec);
        if(ec)return Result{};
        Stamp stamp{time,size};
        if(j.previous&&*j.previous==stamp)return Result{nullptr,stamp,true};
        QFile file(QString::fromUtf8(j.path.c_str()));
        if(!file.open(QIODevice::ReadOnly))return Result{};
        const auto header=file.read(6);
        if(header=="GIF87a"||header=="GIF89a"){
            const auto bytes=header+file.read(qint64(size)+1);
            if(file.error()!=QFileDevice::NoError||uint64_t(bytes.size())!=size||!admitGif(bytes))return Result{};
        }
        auto im=std::make_unique<NativeImage>();
        im->decode(j.path.c_str(),j.linear);
        auto &b=im->base();
        if(!b.loaded||!b.cx||!b.cy||b.cx>8192||b.cy>8192||
           uint64_t(b.cx)*b.cy>16ull*1024*1024||im->memory()>128ull*1024*1024)return Result{};
        if(std::filesystem::last_write_time(path,ec)!=time||ec||
           std::filesystem::file_size(path,ec)!=size||ec)return Result{};
        return Result{std::move(im),stamp,false};
    }catch(...){return Result{};}
}
struct Source {
    obs_source_t *source;
    starter::runtime::AssetWorker<Job,Result,1> worker{decode};
    std::string path;
    bool linear=false,unload=false,pending=false;
    std::unique_ptr<NativeImage> active;
    std::optional<Stamp> stamp;
    Clock::time_point next{};
    unsigned failures=0;
    AnimationClock animationClock;
    std::atomic<uint32_t> w{0},h{0};
    std::atomic<gs_color_space> space{GS_CS_SRGB};
    explicit Source(obs_source_t *s):source(s){}
    void cancel(){worker.cancel(0);pending=false;stamp.reset();failures=0;next={};}
    void clear(){cancel();active.reset();w=0;h=0;space=GS_CS_SRGB;animationClock.reset();}
    void schedule(){
        if(!pending&&!path.empty()&&Clock::now()>=next)
            pending=worker.request(0,Job{path,linear,stamp});
    }
    void update(obs_data_t *d){
        std::string p=obs_data_get_string(d,"file");
        bool l=obs_data_get_bool(d,"linear_alpha"),u=obs_data_get_bool(d,"unload");
        if(p!=path||l!=linear||u!=unload){
            cancel();path=std::move(p);linear=l;unload=u;
        }
        if(path.empty()||(unload&&!obs_source_showing(source))){Graphics g;clear();}
        else schedule();
    }
    void tick(float seconds){
        if(path.empty()||(unload&&!obs_source_showing(source))){
            if(active||pending){Graphics g;clear();}
            return;
        }
        auto r=worker.take(0);
        const bool animate=active&&active->base().is_animated_gif&&obs_source_showing(source);
        std::optional<Graphics> graphics;
        if((r&&r->asset)||animate)graphics.emplace();
        if(r){
            pending=false;
            bool good=r->unchanged;
            if(r->asset){
                r->asset->upload();
                if(r->asset->base().texture){
                    active=std::move(r->asset);w=active->base().cx;h=active->base().cy;
                    space=active->base().format==GS_RGBA16F?GS_CS_709_SCRGB:GS_CS_SRGB;
                    animationClock.reset();good=true;
                }
            }
            if(good){stamp=r->stamp;failures=0;next=Clock::now()+1s;}
            else{
                failures=std::min(failures+1,7u);
                next=Clock::now()+std::chrono::milliseconds(std::min(8000u,125u<<(failures-1)));
            }
        }
        schedule();
        if(active&&active->base().is_animated_gif&&obs_source_showing(source)){
            const double step=animationClock.advance(seconds);
            if(step>0)active->advance(uint64_t(step*1e9));
        }else animationClock.reset();
    }
    ~Source(){worker.stop();Graphics g;active.reset();}
};
const char *name(void*){return "Async Image (Streaming Media)";}
void *create(obs_data_t *d,obs_source_t *s){
    try{auto p=std::make_unique<Source>(s);p->update(d);return p.release();}
    catch(...){return nullptr;}
}
void destroy(void *p){delete static_cast<Source*>(p);}
void update(void *p,obs_data_t *d){static_cast<Source*>(p)->update(d);}
void tick(void *p,float dt){static_cast<Source*>(p)->tick(dt);}
void defaults(obs_data_t *d){obs_data_set_default_bool(d,"unload",false);obs_data_set_default_bool(d,"linear_alpha",false);}
obs_properties_t *properties(void*){
    auto *p=obs_properties_create();
    obs_properties_add_path(p,"file","Image File",OBS_PATH_FILE,"Images (*.png *.jpg *.jpeg *.gif *.bmp *.tga *.webp *.jxr);;All Files (*.*)",nullptr);
    obs_properties_add_bool(p,"unload","Unload image when not showing");
    obs_properties_add_bool(p,"linear_alpha","Apply alpha in linear space");
    return p;
}
void render(void *p,gs_effect_t *effect){
    auto &a=static_cast<Source*>(p)->active;
    if(!a||!a->base().texture||!effect)return;
    auto &b=a->base();
    auto previous=gs_framebuffer_srgb_enabled();
    gs_enable_framebuffer_srgb(true);
    gs_blend_state_push();gs_blend_function(GS_BLEND_ONE,GS_BLEND_INVSRCALPHA);
    gs_effect_set_texture_srgb(gs_effect_get_param_by_name(effect,"image"),b.texture);
    gs_draw_sprite(b.texture,0,b.cx,b.cy);
    gs_blend_state_pop();gs_enable_framebuffer_srgb(previous);
}
}
void registerAsyncImageSource(){
    obs_source_info i{};
    i.id="streaming_media_async_image";i.type=OBS_SOURCE_TYPE_INPUT;
    i.output_flags=OBS_SOURCE_VIDEO|OBS_SOURCE_SRGB;
    i.get_name=name;i.create=create;i.destroy=destroy;i.update=update;
    i.get_defaults=defaults;i.get_properties=properties;i.video_tick=tick;i.video_render=render;
    i.get_width=[](void *p){return static_cast<Source*>(p)->w.load();};
    i.get_height=[](void *p){return static_cast<Source*>(p)->h.load();};
    i.video_get_color_space=[](void *p,size_t,const enum gs_color_space *){return static_cast<Source*>(p)->space.load();};
    i.icon_type=OBS_ICON_TYPE_IMAGE;
    obs_register_source(&i);
}
