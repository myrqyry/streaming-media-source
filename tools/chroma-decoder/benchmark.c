// Isolated CPU interpolation cost, not full decoder or stream throughput.
#define _POSIX_C_SOURCE 200809L
#include "chroma-reconstruct.h"
#include <stdio.h>
#include <stdlib.h>
#include <time.h>
static double now(void){
    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC,&t);
    return t.tv_sec*1000.+t.tv_nsec/1e6;
}
static int compare(const void *a,const void*b){
    double x=*(const double*)a,y=*(const double*)b;
    return (x>y)-(x<y);
}
int main(void){
    const unsigned sizes[][2]={{854,480},{1280,720},{1920,1080}};
    for(unsigned k=0;k<3;k++){
        unsigned w=sizes[k][0],h=sizes[k][1];size_t n=(size_t)w*h,c=n/4;
        uint8_t *mem=malloc(n*3+c*3);
        if(!mem)return 1;
        uint8_t*y=mem,*u=y+n,*v=u+c,*guide=v+c,*ou=guide+c,*ov=ou+n;
        uint32_t seed=1;
        for(size_t i=0;i<n+2*c;i++){seed=seed*1664525u+1013904223u;mem[i]=(uint8_t)(seed>>24);}
        struct sm_chroma_input in={w,h,y,u,v,w,w/2,w/2,SM_CHROMA_LEFT,false};
        double t[12];unsigned checksum=0;
        for(int i=-3;i<12;i++){
            double start=now();
            if(!sm_chroma_reconstruct(&in,guide,c,ou,ov,n))return 2;
            double elapsed=now()-start;
            if(i>=0){t[i]=elapsed;checksum+=ou[(i*9137u)%n]+ov[(i*12983u)%n];}
        }
        qsort(t,12,sizeof(double),compare);
        printf("CHROMA_CPU %ux%u median=%.3f ms min=%.3f max=%.3f checksum=%u\n",w,h,(t[5]+t[6])*.5,t[0],t[11],checksum);
        free(mem);
    }
}
