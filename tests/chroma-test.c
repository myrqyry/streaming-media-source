#include "chroma-reconstruct.h"
#undef NDEBUG
#include <assert.h>
#include <stdio.h>
#include <string.h>
int main(void){
 enum {W=8,H=6,S=12,C=6};
 uint8_t y[S*H],u[C*H/2],v[C*H/2],uv[C*2*H/2],outU[W*H],outV[W*H];
 uint8_t guide[W*H/4];
 memset(y,90,sizeof y);memset(u,110,sizeof u);memset(v,140,sizeof v);
 for(int i=0;i<C*H/2;i++){uv[2*i]=u[i];uv[2*i+1]=v[i];}
 struct sm_chroma_input in={W,H,y,u,v,S,C,C,SM_CHROMA_CENTER,false};
 assert(sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 for(int i=0;i<W*H;i++)assert(outU[i]==110&&outV[i]==140);
 // Flat luma cannot infer a chroma edge. Center-sited bilinear at x=1
 // is 75% sample 0, 25% sample 1.
 for(int j=0;j<H/2;j++)for(int i=0;i<W/2;i++){u[j*C+i]=i<1?40:200;v[j*C+i]=i<1?200:40;uv[(j*C+i)*2]=u[j*C+i];uv[(j*C+i)*2+1]=v[j*C+i];}
 assert(sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 assert(outU[0]==40&&outU[1]==80&&outU[2]==160&&outU[3]==200);
 // Luma-correlated step: edge-adaptive output closer to known 4:4:4.
 for(int j=0;j<H;j++)for(int i=0;i<W;i++)y[j*S+i]=i<2?32:220;
 assert(sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 assert(outU[1]<60&&outU[2]>180&&outV[1]>180&&outV[2]<60);
 uint8_t a[W*H],b[W*H];memcpy(a,outU,sizeof a);memcpy(b,outV,sizeof b);
 in.u=uv;in.v=NULL;in.u_stride=C*2;in.nv12=true;
 assert(sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 assert(!memcmp(a,outU,sizeof a)&&!memcmp(b,outV,sizeof b));
 in.siting=SM_CHROMA_LEFT;
 assert(sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 in.width=7;assert(!sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 in.width=W;in.y_stride=1;assert(!sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 in.y_stride=SIZE_MAX;assert(!sm_chroma_reconstruct(&in,guide,sizeof guide,outU,outV,sizeof outU));
 in.y_stride=S;assert(!sm_chroma_reconstruct(&in,guide,1,outU,outV,sizeof outU));
 puts("CHROMA_TEST constant, bilinear, luma edge, NV12 parity, bounds PASS");
}
