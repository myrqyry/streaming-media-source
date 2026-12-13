// Real decoded-plane qualification in isolated libobs, no provider requests.
#include <obs.h>
#include <obs-module.h>
#include <util/platform.h>
#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstring>
#include <thread>
#include <vector>

#ifndef SM_CHROMA_WIDTH
#define SM_CHROMA_WIDTH 128
#define SM_CHROMA_HEIGHT 96
#endif
constexpr unsigned W=SM_CHROMA_WIDTH,H=SM_CHROMA_HEIGHT;
static bool load(const char*module,const char*data){
    obs_module_t*m=nullptr;
    return obs_open_module(&m,module,data)==MODULE_SUCCESS&&obs_init_module(m);
}
struct Snapshot {
    bool valid=false,full=false,flip=false;
    unsigned format=0,w=0,h=0,trc=0;
    float matrix[16]{},min[3]{},max[3]{};
    uint64_t timestamp=0;
    std::vector<uint8_t> y,u,v;
};
static Snapshot readFrame(obs_source_t*s){
    auto until=std::chrono::steady_clock::now()+std::chrono::seconds(5);
    do{
        auto*f=obs_source_get_frame(s);
        if(f){
            Snapshot r;
            r.format=f->format;r.w=f->width;r.h=f->height;r.full=f->full_range;r.flip=f->flip;r.trc=f->trc;r.timestamp=f->timestamp;
            memcpy(r.matrix,f->color_matrix,sizeof r.matrix);memcpy(r.min,f->color_range_min,sizeof r.min);memcpy(r.max,f->color_range_max,sizeof r.max);
            if(f->width==W&&f->height==H&&(f->format==VIDEO_FORMAT_I420||f->format==VIDEO_FORMAT_I444)){
                auto plane=[&](unsigned index,unsigned w,unsigned h){
                    std::vector<uint8_t> out;
                    if(!f->data[index]||f->linesize[index]<w)return out;
                    out.resize(w*h);
                    for(unsigned y=0;y<h;y++)memcpy(out.data()+y*w,f->data[index]+y*f->linesize[index],w);
                    return out;
                };
                unsigned divisor=f->format==VIDEO_FORMAT_I420?2:1;
                r.y=plane(0,W,H);r.u=plane(1,W/divisor,H/divisor);r.v=plane(2,W/divisor,H/divisor);
                r.valid=r.y.size()==W*H&&r.u.size()==W*H/(divisor*divisor)&&r.v.size()==r.u.size();
            }
            obs_source_release_frame(s,f);
            if(r.valid)return r;
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }while(std::chrono::steady_clock::now()<until);
    return {};
}
int main(int argc,char**argv){
    if(argc!=5||!obs_startup("en-US",nullptr,nullptr))return 2;
    obs_audio_info ai{48000,SPEAKERS_STEREO};if(!obs_reset_audio(&ai))return 3;
    obs_video_info vi{};vi.graphics_module="libobs-opengl";vi.fps_num=30;vi.fps_den=1;vi.base_width=vi.output_width=W;vi.base_height=vi.output_height=H;vi.output_format=VIDEO_FORMAT_RGBA;
    if(obs_reset_video(&vi)!=OBS_VIDEO_SUCCESS||!load(argv[1],argv[2])||!load(argv[3],argv[2]))return 4;
    auto*d=obs_data_create();obs_data_set_bool(d,"is_local_file",true);obs_data_set_string(d,"local_file",argv[4]);
    obs_data_set_bool(d,"looping",true);obs_data_set_bool(d,"restart_on_activate",false);obs_data_set_bool(d,"hw_decode",false);
    obs_data_set_bool(d,"log_changes",false);obs_data_set_bool(d,"clear_on_media_end",false);
    auto*stock=obs_source_create_private("ffmpeg_source","Stock decoder fixture",d);
    auto*wet=obs_source_create_private("streaming_media_chroma_decoder","Chroma decoder fixture",d);
    obs_data_release(d);if(!stock||!wet)return 5;
    for(auto*s:{stock,wet}){obs_source_inc_showing(s);obs_source_media_restart(s);}
    auto a=readFrame(stock),b=readFrame(wet);
    bool formats=a.valid&&b.valid&&a.format==VIDEO_FORMAT_I420&&b.format==VIDEO_FORMAT_I444;
    bool metadata=formats&&a.w==b.w&&a.h==b.h&&a.trc==b.trc&&a.full==b.full&&a.flip==b.flip&&a.timestamp&&b.timestamp&&
        !memcmp(a.matrix,b.matrix,sizeof a.matrix)&&!memcmp(a.min,b.min,sizeof a.min)&&!memcmp(a.max,b.max,sizeof a.max);
    bool luma=formats&&a.y==b.y;
    bool edge=false,constant=false;
    if(formats){
        unsigned j=H/2;
        auto ix=[&](unsigned x){return j*W+x;};
        edge=b.u[ix(W/2-1)]<60&&b.u[ix(W/2)]>180&&b.v[ix(W/2-1)]>180&&b.v[ix(W/2)]<60;
        constant=b.u[ix(8)]==40&&b.u[ix(W-8)]==200&&b.v[ix(8)]==200&&b.v[ix(W-8)]==40;
    }
    calldata_t call;calldata_init(&call);
    bool receipt=proc_handler_call(obs_source_get_proc_handler(wet),"sm_chroma_decoder_v1",&call)&&calldata_int(&call,"frames")>0;
    calldata_free(&call);
    for(auto*s:{stock,wet}){obs_source_media_stop(s);obs_source_dec_showing(s);obs_source_release(s);}
    obs_wait_for_destroy_queue();obs_shutdown();
    printf("CHROMA_DECODE formats=%d metadata=%d luma=%d edge=%d flat=%d receipt=%d\n",formats,metadata,luma,edge,constant,receipt);
    return !(formats&&metadata&&luma&&edge&&constant&&receipt);
}
