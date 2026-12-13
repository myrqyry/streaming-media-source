#!/usr/bin/env python3
"""Build a distinct local OBS decoder from the inspected upstream commit.

No installation, source checkout modification, or default decoder replacement.
Linux only; use the matching local libobs and FFmpeg development packages.
"""
import pathlib
import subprocess
import sys

PIN = "523ddeec9c88e721130ee573f1a37b25e19f239e"
HERE = pathlib.Path(__file__).resolve().parent
def main():
    checkout, out = map(pathlib.Path, sys.argv[1:])
    out = out.resolve()
    out.mkdir()
    paths = subprocess.check_output(["git","-C",str(checkout),"ls-tree","-r","--name-only",PIN,"shared/media-playback/media-playback"],text=True).splitlines()
    paths += ["plugins/obs-ffmpeg/"+x for x in ("obs-ffmpeg-source.c","obs-ffmpeg-compat.h","obs-ffmpeg-formats.h")]
    for path in paths:
        dest=out/path
        dest.parent.mkdir(parents=True,exist_ok=True)
        dest.write_bytes(subprocess.check_output(["git","-C",str(checkout),"show",PIN+":"+path]))
    def replace(path, old, new):
        p=out/path
        s=p.read_text()
        if s.count(old)!=1: raise RuntimeError("upstream seam changed: "+str(path))
        p.write_text(s.replace(old,new,1))
    mp="shared/media-playback/media-playback/"
    ff="plugins/obs-ffmpeg/obs-ffmpeg-source.c"
    replace(mp+"media-playback.h","\tmp_stop_cb stop_cb;","\tmp_stop_cb stop_cb;\n\tvoid (*chroma_cb)(void *opaque);")
    replace(mp+"media.h","\tmp_stop_cb stop_cb;","\tmp_stop_cb stop_cb;\n\tvoid (*chroma_cb)(void *opaque);\n\tuint8_t *chroma_scratch;\n\tsize_t chroma_capacity;")
    replace(mp+"media.c",'#include "closest-format.h"','#include "closest-format.h"\n#include "chroma-reconstruct.h"')
    replace(mp+"media.c","\tmedia->stop_cb = info->stop_cb;","\tmedia->stop_cb = info->stop_cb;\n\tmedia->chroma_cb = info->chroma_cb;")
    replace(mp+"media.c","\tav_freep(&media->scale_pic[0]);","\tav_freep(&media->scale_pic[0]);\n\tav_freep(&media->chroma_scratch);")
    # Build a temporary metadata view only. The original decoder frame
    # remains untouched and OBS copies the output before callback return.
    replace(mp+"media.c","\tif (preload) {\n\t\tif (m->seek_next_ts",'''    struct obs_source_frame reconstructed;
    if (m->chroma_cb && !m->full_decode && !m->swscale &&
        (frame->format==VIDEO_FORMAT_I420 || frame->format==VIDEO_FORMAT_NV12) &&
        frame->trc==VIDEO_TRC_SRGB && !frame->flip &&
        !(f->flags & AV_FRAME_FLAG_INTERLACED) &&
        (f->chroma_location==AVCHROMA_LOC_LEFT || f->chroma_location==AVCHROMA_LOC_CENTER) &&
        f->linesize[0]>0 && f->linesize[1]>0 &&
        (frame->format==VIDEO_FORMAT_NV12 || f->linesize[2]>0)) {
        struct sm_chroma_input input={frame->width,frame->height,
            frame->data[0],frame->data[1],frame->data[2],
            frame->linesize[0],frame->linesize[1],frame->linesize[2],
            f->chroma_location==AVCHROMA_LOC_LEFT?SM_CHROMA_LEFT:SM_CHROMA_CENTER,
            frame->format==VIDEO_FORMAT_NV12};
        if(sm_chroma_valid(&input)){
            size_t pixels=(size_t)input.width*input.height;
            size_t need=pixels*2+pixels/4;
            if(m->chroma_capacity<need){
                uint8_t *p=av_realloc(m->chroma_scratch,need);
                if(p){m->chroma_scratch=p;m->chroma_capacity=need;}
            }
            if(m->chroma_capacity>=need && sm_chroma_reconstruct(&input,
                m->chroma_scratch,pixels/4,m->chroma_scratch+pixels/4,
                m->chroma_scratch+pixels/4+pixels,pixels)){
                reconstructed=*frame;
                reconstructed.format=VIDEO_FORMAT_I444;
                reconstructed.data[1]=m->chroma_scratch+pixels/4;
                reconstructed.data[2]=reconstructed.data[1]+pixels;
                reconstructed.linesize[1]=reconstructed.linesize[2]=input.width;
                frame=&reconstructed;
                m->chroma_cb(m->opaque);
            }
        }
    }
\tif (preload) {\n\t\tif (m->seek_next_ts''')
    replace(ff,"\tmedia_playback_t *media;","\tmedia_playback_t *media;\n\tvolatile long chroma_frames;")
    replace(ff,"static void ffmpeg_source_open(struct ffmpeg_source *s)",'''static void sm_chroma_frame(void *opaque){
    struct ffmpeg_source *s=opaque;
    os_atomic_inc_long(&s->chroma_frames);
}
static void sm_chroma_status(void *opaque,calldata_t *out){
    struct ffmpeg_source *s=opaque;
    calldata_set_int(out,"frames",os_atomic_load_long(&s->chroma_frames));
}
static void ffmpeg_source_open(struct ffmpeg_source *s)''')
    replace(ff,"\t\t\t.stop_cb = media_stopped,","\t\t\t.stop_cb = media_stopped,\n\t\t\t.chroma_cb = sm_chroma_frame,")
    replace(ff,'\tproc_handler_add(ph, "void restart()", restart_proc, s);','\tproc_handler_add(ph, "void restart()", restart_proc, s);\n\tproc_handler_add(ph, "void sm_chroma_decoder_v1(out int frames)", sm_chroma_status, s);')
    replace(ff,'.id = "ffmpeg_source",','.id = "streaming_media_chroma_decoder",')
    replace(ff,'return obs_module_text("FFmpegSource");','return "Streaming Media experimental chroma decoder";')
    (out/"module.c").write_text("""#include <obs-module.h>
OBS_DECLARE_MODULE()
extern struct obs_source_info ffmpeg_source;
const char *obs_module_text(const char *key){return key;}
bool obs_module_load(void){obs_register_source(&ffmpeg_source);return true;}
""")
    # No duplicate module or media-playback symbols exported.
    flags=subprocess.check_output(["pkg-config","--cflags","--libs","libobs","libavdevice","libavformat","libavcodec","libavutil","libswscale"],text=True).split()
    sources=[out/ff,out/"module.c"]+list((out/mp).glob("*.c"))
    command=["cc","-shared","-fPIC","-O3","-std=gnu17","-fvisibility=hidden","-I"+str(HERE),"-I"+str(out/"shared/media-playback"),"-I"+str(out/"plugins/obs-ffmpeg"),"-I"+subprocess.check_output(["pkg-config","--variable=includedir","libobs"],text=True).strip()+"/obs",*map(str,sources),"-o",str(out/"sm-chroma-decoder.so"),*flags,"-pthread","-lm"]
    subprocess.run(command,check=True)
    (out/"UPSTREAM-COMMIT").write_text(PIN+"\n")
    print(out/"sm-chroma-decoder.so")
if __name__=="__main__":
    if len(sys.argv)!=3:sys.exit("usage: build-local.py OBS_GIT_CHECKOUT NEW_OUTPUT_DIRECTORY")
    main()
