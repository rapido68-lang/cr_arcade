/* png_write.h -- tiny dependency-free RGB PNG writer (stored DEFLATE). */
#ifndef PNG_WRITE_H
#define PNG_WRITE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

static uint32_t pw__crc_tab[256];
static int pw__crc_ready = 0;
static void pw__crc_init(void){
    for (uint32_t n=0;n<256;n++){ uint32_t c=n;
        for(int k=0;k<8;k++){ c=(c&1)?0xedb88320u^(c>>1):c>>1; }
        pw__crc_tab[n]=c; }
    pw__crc_ready=1;
}
static uint32_t pw__crc(uint32_t crc,const uint8_t*b,size_t n){
    for(size_t i=0;i<n;i++){ crc=pw__crc_tab[(crc^b[i])&0xff]^(crc>>8); }
    return crc;
}
static void pw__p32(FILE*f,uint32_t v){fputc(v>>24,f);fputc(v>>16,f);fputc(v>>8,f);fputc(v,f);}
static void pw__chunk(FILE*f,const char*t,const uint8_t*d,uint32_t len){
    pw__p32(f,len); fwrite(t,1,4,f); if(len)fwrite(d,1,len,f);
    uint32_t c=0xffffffffu; c=pw__crc(c,(const uint8_t*)t,4); c=pw__crc(c,d,len);
    pw__p32(f,c^0xffffffffu);
}
/* rgb: w*h*3 bytes */
static int png_write_rgb(const char*path,const uint8_t*rgb,int w,int h){
    if(!pw__crc_ready) pw__crc_init();
    FILE*f=fopen(path,"wb"); if(!f) return 1;
    static const uint8_t sig[8]={137,80,78,71,13,10,26,10}; fwrite(sig,1,8,f);
    uint8_t ih[13]={(uint8_t)(w>>24),(uint8_t)(w>>16),(uint8_t)(w>>8),(uint8_t)w,
                    (uint8_t)(h>>24),(uint8_t)(h>>16),(uint8_t)(h>>8),(uint8_t)h,
                    8,2,0,0,0};
    pw__chunk(f,"IHDR",ih,13);
    size_t raw=(size_t)h*(1+(size_t)w*3); uint8_t*r=malloc(raw); size_t p=0;
    for(int y=0;y<h;y++){ r[p++]=0; memcpy(r+p,rgb+(size_t)y*w*3,(size_t)w*3); p+=(size_t)w*3; }
    size_t cap=raw+raw/65535*5+64; uint8_t*z=malloc(cap); size_t zp=0;
    z[zp++]=0x78; z[zp++]=0x01; size_t off=0;
    while(off<raw){ size_t n=raw-off; if(n>65535)n=65535; int fin=(off+n>=raw);
        z[zp++]=fin?1:0; z[zp++]=n&0xff; z[zp++]=n>>8; z[zp++]=~n&0xff; z[zp++]=(~n>>8);
        memcpy(z+zp,r+off,n); zp+=n; off+=n; }
    uint32_t a=1,b=0; for(size_t i=0;i<raw;i++){a=(a+r[i])%65521;b=(b+a)%65521;}
    uint32_t ad=(b<<16)|a; z[zp++]=ad>>24;z[zp++]=ad>>16;z[zp++]=ad>>8;z[zp++]=ad;
    pw__chunk(f,"IDAT",z,(uint32_t)zp); pw__chunk(f,"IEND",NULL,0);
    fclose(f); free(r); free(z); return 0;
}
#endif
