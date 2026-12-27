#pragma once
#include <atomic>
#include <cmath>
#include <stdint.h>
#include <string.h>

namespace Board {
// A single producer (the serialized output path) and a single OLED reader.
// Never block the audio task or allocate in the PCM callback.
struct Spectrum {
  static constexpr unsigned N=256, Bands=16;
  std::atomic<bool> ready{false};
  int16_t pcm[N]{};
  unsigned used=0, part=0, hz=0, owner=0;
  int sum=0;
  uint8_t level[Bands]{}, cap[Bands]{};
  void feed(unsigned source,unsigned rate,const int32_t* stereo,size_t count) {
    if(!rate || ready.load(std::memory_order_acquire)) return;
    if(rate!=hz || source!=owner) {
      hz=rate; owner=source; used=part=0; sum=0;
    }
    const unsigned stride=rate>=24000?(rate+8000)/16000:1;
    while(count--) {
      sum+=(stereo[0]>>17)+(stereo[1]>>17);
      stereo+=2;
      if(++part<stride) continue;
      pcm[used++]=int16_t(sum/int(stride));
      part=0; sum=0;
      if(used==N) {
        used=0;
        ready.store(true,std::memory_order_release);
        break;
      }
    }
  }
  bool tick(bool audible) {
    bool fresh=false;
    uint8_t target[Bands]{};
    if(ready.load(std::memory_order_acquire)) {
      if(audible) { analyze(target); fresh=true; }
      ready.store(false,std::memory_order_release);
    }
    for(unsigned b=0;b<Bands;b++) {
      if(!audible) {level[b]=cap[b]=0;continue;}
      int fall=int(level[b])-3;
      level[b]=target[b]>fall?target[b]:fall;
      cap[b]=level[b]>=cap[b]?level[b]:cap[b]-1;
    }
    return fresh;
  }
  void analyze(uint8_t* result) const {
    // Radix-2 FFT with a triangular window. Scratch is off the loop stack.
    static float re[N],im[N];
    memset(im,0,sizeof im);
    int total=0;
    for(auto x:pcm) total+=x;
    for(unsigned i=0,j=0;i<N;i++) {
      re[j]=(pcm[i]-total/int(N))*float(i<128?i:255-i)/128.f;
      unsigned bit=N/2;
      while(bit && (j&bit)) {j^=bit; bit>>=1;}
      j^=bit;
    }
    for(unsigned half=1;half<N;half*=2) {
      float angle=-3.14159265f/half, a=cosf(angle),b=sinf(angle),x=1,y=0;
      for(unsigned k=0;k<half;k++) {
        for(unsigned i=k;i<N;i+=2*half) {
          unsigned j=i+half;
          float r=x*re[j]-y*im[j], q=x*im[j]+y*re[j];
          re[j]=re[i]-r; im[j]=im[i]-q;
          re[i]+=r; im[i]+=q;
        }
        float u=x*a-y*b; y=x*b+y*a; x=u;
      }
    }
    static constexpr uint8_t edge[]={1,2,3,4,5,7,9,12,16,21,27,35,46,60,78,101,128};
    for(unsigned b=0;b<Bands;b++) {
      float power=0;
      for(unsigned k=edge[b];k<edge[b+1];k++) {
        float p=re[k]*re[k]+im[k]*im[k];
        if(p>power) power=p;
      }
      // Logarithmic display in roughly 2 dB steps. A silent bin stays black.
      int h=0;
      while(power>1000000.f && h<27) {power*=0.63f;++h;}
      result[b]=h;
    }
  }
};
}
