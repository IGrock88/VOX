#pragma once
#include <algorithm>
#include <cmath>
#include <cstring>

// One-pole high-pass for low-frequency rumble. 16 kHz mono, signed 16-bit.
// State belongs only to this recording. The Blood byte slice may be unaligned.
inline void copyAudio(unsigned char* dst,const short* pcm,size_t count,bool suppress){
    if(!suppress){
        if(count)std::memcpy(dst,pcm,count*sizeof(short));
        return;
    }
    const float decay=std::exp(-6.2831853f*100.f/16000.f);
    float last=0,prev=0;
    for(size_t i=0;i<count;i++){
        float x=pcm[i];
        last=(x-prev)+decay*last;
        prev=x;
        short sample=(short)std::clamp(last,-32768.f,32767.f);
        std::memcpy(dst+i*sizeof(short),&sample,sizeof(sample));
    }
}
