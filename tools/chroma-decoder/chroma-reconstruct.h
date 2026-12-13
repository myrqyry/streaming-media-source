// SPDX-License-Identifier: GPL-3.0-or-later
// Original bounded luma-guided chroma interpolation. No imported shader.
#pragma once
#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

enum sm_chroma_siting { SM_CHROMA_LEFT, SM_CHROMA_CENTER };
struct sm_chroma_input {
    unsigned width,height;
    const uint8_t *y,*u,*v;
    size_t y_stride,u_stride,v_stride;
    enum sm_chroma_siting siting;
    bool nv12;
};
static inline unsigned sm_chroma_abs(int x){return (unsigned)(x<0?-x:x);}
static inline bool sm_chroma_valid(const struct sm_chroma_input *p){
    return p&&p->width>=2&&p->height>=2&&p->width<=1920&&p->height<=1080&&
        !(p->width&1)&&!(p->height&1)&&p->y&&p->u&&(p->nv12||p->v)&&
        p->y_stride>=p->width&&p->y_stride<=SIZE_MAX/p->height&&
        p->u_stride>=p->width/(p->nv12?1:2)&&p->u_stride<=SIZE_MAX/(p->height/2)&&
        (p->nv12||(p->v_stride>=p->width/2&&p->v_stride<=SIZE_MAX/(p->height/2)))&&
        (p->siting==SM_CHROMA_LEFT||p->siting==SM_CHROMA_CENTER);
}
static inline bool sm_chroma_reconstruct(const struct sm_chroma_input*p,
                                         uint8_t*guide,size_t guide_size,
                                         uint8_t*out_u,uint8_t*out_v,size_t plane_size){
    if(!sm_chroma_valid(p)||!guide||!out_u||!out_v)return false;
    const unsigned w=p->width,h=p->height,cw=w/2,ch=h/2;
    if(guide_size<(size_t)cw*ch||plane_size<(size_t)w*h)return false;
    unsigned similarity[256];
    for(unsigned i=0;i<256;i++)similarity[i]=65536/(16+i*i);
    for(unsigned j=0;j<ch;j++){
        const uint8_t *a=p->y+2*j*p->y_stride,*b=a+p->y_stride;
        for(unsigned i=0;i<cw;i++){
            unsigned x=2*i;
            guide[j*cw+i]=(uint8_t)(p->siting==SM_CHROMA_LEFT?
                (a[x]+b[x]+1)/2:(a[x]+a[x+1]+b[x]+b[x+1]+2)/4);
        }
    }
    for(unsigned y=0;y<h;y++){
        const unsigned j=y/2, y0=(y&1)||j==0?j:j-1;
        const unsigned y1=(y&1)&&j+1<ch?j+1:j;
        const unsigned wy=(y&1)?1:3;
        const unsigned rows[2]={y0,y1},ys[2]={4-wy,wy};
        const uint8_t* luma=p->y+y*p->y_stride;
        for(unsigned x=0;x<w;x++){
            const unsigned i=x/2;
            const bool left=p->siting==SM_CHROMA_LEFT;
            const unsigned x0=left||(x&1)||i==0?i:i-1;
            const unsigned x1=(x&1)&&i+1<cw?i+1:i;
            const unsigned wx=left?((x&1)?2:0):((x&1)?1:3);
            const unsigned cols[2]={x0,x1},xs[2]={4-wx,wx};
            unsigned sum=0,su=0,sv=0;
            for(unsigned dy=0;dy<2;dy++)for(unsigned dx=0;dx<2;dx++){
                const unsigned r=rows[dy],c=cols[dx];
                const unsigned weight=ys[dy]*xs[dx]*similarity[sm_chroma_abs((int)luma[x]-guide[r*cw+c])];
                const unsigned u=p->u[r*p->u_stride+c*(p->nv12?2:1)];
                const unsigned v=p->nv12?p->u[r*p->u_stride+2*c+1]:p->v[r*p->v_stride+c];
                sum+=weight;su+=weight*u;sv+=weight*v;
            }
            // Positive normalized weights preserve sample extrema and range.
            out_u[(size_t)y*w+x]=(uint8_t)((su+sum/2)/sum);
            out_v[(size_t)y*w+x]=(uint8_t)((sv+sum/2)/sum);
        }
    }
    return true;
}
