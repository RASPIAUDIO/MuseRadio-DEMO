#pragma once
#include <algorithm>
#include "WakeDecimator.h"
#include <atomic>
#include <cstdint>
#include <cstring>
#include <cmath>
#include <esp_heap_caps.h>
#include <esp_timer.h>

namespace MuseWake {
// Mono 16 kHz acoustic reference, after the player EQ and before the analog
// gain. Single producer. The detector never waits for the playback task.
struct Echo {
  static constexpr unsigned size=8192,taps=112, block=160;
  // Retain a full search window even when a source switch delays the worker.
  static constexpr unsigned searchReserve=2048;
  static_assert(!(size & (size-1)), "Echo ring size must be a power of two");
  struct alignas(16) Buffers {
    int16_t history[size];
    float weight[taps], x[taps+block];
    // Reuse first differences across all 440 delay candidates (PSRAM).
    float referenceDiff[1350+block], micDiff[block/2];
    int16_t residual[block];
  };
  Buffers *buf=nullptr;
  std::atomic<bool> enabled{false};
  std::atomic<unsigned> head{0}, discontinuity{0}, processed{0}, slips{0}, removed{0};
  std::atomic<unsigned> alignment{0},correlation{0};
  std::atomic_flag writer=ATOMIC_FLAG_INIT;
  WakeDecimator decimator;
  unsigned rate=0,source=0,phase=0,count=0;
  int32_t sum=0;
  int64_t last=0;
  unsigned cursor=0,generation=0,tick=0,grid=0,lastEnd=0,idle=0,age=0;
  float previousMic=0, previousOut=0;
  unsigned poor=0;
  bool synced=false;
  bool init() {
    buf=(Buffers*)heap_caps_aligned_calloc(16,1,sizeof(Buffers),MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM);
    return buf!=nullptr;
  }
  void write(unsigned src,unsigned hz,const int32_t* pcm,size_t frames) {
    if (!enabled.load() || !frames || !pcm || hz<8000 || hz>192000 || writer.test_and_set()) return;
    const auto now=esp_timer_get_time();
    if (hz!=rate || source!=src || now-last>95000) {
      rate=hz; source=src; phase=count=0; sum=0; decimator={};
      ++discontinuity;
    }
    last=now;
    auto end=head.load();
    if (hz==44100 || hz==48000) {
      const auto period=hz/100;
      for (;frames;--frames,pcm+=2) {
        int16_t sample;
        if (decimator.push((pcm[0]>>16)+(pcm[1]>>16),period,sample))
          buf->history[end++&(size-1)]=sample;
      }
    } else for (;frames;--frames,pcm+=2) {
      sum+=(pcm[0]>>16)+(pcm[1]>>16); ++count;
      phase+=16000;
      if (phase<hz) continue;
      const int16_t sample=sum/int(2*count);
      do {
        buf->history[end++&(size-1)]=sample;
        phase-=hz;
      } while (phase>=hz);
      sum=0;count=0;
    }
    head.store(end);
    writer.clear();
  }
  void reset() {
    synced=false; tick=0; age=poor=idle=0;
    previousOut=previousMic=0;
    alignment=correlation=removed=0;
  }
  float ref(unsigned i) const { return float(buf->history[i&(size-1)]); }
  // Estimate the echo delay directly from the shared-clock audio, ignoring
  // scheduling jitter in I2S reads and writes. Correlate first differences
  // to avoid locking to bass notes. The search runs outside audio callbacks.
  void align(const int16_t* mic,unsigned end) {
    if (end<1800 || head.load()-end>size-searchReserve) return;
    float best=0;
    int peakAt=0;
    float energy=1;
    for(int i=4;i<160;i+=2) {
      float y=mic[i]-mic[i-4];buf->micDiff[i/2]=y;energy+=y*y;
    }
    if (energy<80*15*15) return;
    constexpr int maxLag=1350;
    for (unsigned i=4;i<maxLag+block-40;++i) {
      const auto at=end-block-maxLag+i;
      buf->referenceDiff[i]=ref(at)-ref(at-4);
    }
    auto match=[&](int lag) {
      const auto* diff=buf->referenceDiff+(maxLag-lag);
      float dot=0,power=1;
      for(int i=4;i<160;i+=2) {
        float x=diff[i];
        float y=buf->micDiff[i/2];
        dot+=x*y;
        power+=x*x;
      }
      float score=dot*dot/(energy*power);
      if (score>best) { best=score; peakAt=lag; }
    };
    // Cover all delay residues over three searches, including broadband noise.
    const int first=40+int(grid++%3);
    for(int lag=first;lag<=1350;lag+=3) match(lag);
    int coarse=peakAt;
    for(int lag=std::max(coarse-3,40);lag<=std::min(coarse+3,1350);lag++) match(lag);
    correlation=unsigned(100*best);
    if(best<(synced?0.57f:0.43f)) return;
    const auto target=end-block-peakAt+18;
    const int delta=int(target-cursor);
    // Timestamps track completed TX writes. A callback boundary can move
    // substantially without changing the acoustic path. Keep a working
    // filter through periodic music peaks and near-end speech.
    if (synced && ((delta>=-11 && delta<=24) || (!poor && removed>=45))) return;
    if (synced) ++slips;
    // Keep the learned room response on a timing slip. A new source,
    // a dropped input block or a divergent filter still gets a clean start.
    if (!synced) memset(buf->weight,0,sizeof(buf->weight));
    cursor=target;
    alignment=peakAt;
    previousMic=previousOut=0;
    age=poor=0;
    synced=true;
  }
  // Prewhitened normalized LMS. Learn the short loudspeaker-to-mic response.
  // Stop adapting in quiet sections and limit changes during double talk.
  template<class Sink> void process(int16_t* mic,unsigned end,unsigned gen,Sink emit) {
    if (gen!=generation) { reset(); generation=gen; }
    if (end==lastEnd) ++idle; else idle=0;
    lastEnd=end;
    if (!gen || idle>=5) { reset();emit(mic,block);return; }
    if (synced && (head.load()-cursor>size-2*taps || head.load()-cursor<block)) {
      ++slips; reset();
    }
    if (tick++%(synced && poor<4 ? 12:5)==0) align(mic,end);
    if (!synced) { emit(mic,block);return; }
    constexpr float alpha=.86f;
    float* const x=buf->x;
    float* const w=buf->weight;
    float prev=ref(cursor-taps);
    for(unsigned i=0;i<block+taps-1;i++) {
      const float v=ref(cursor-taps+1+i);
      x[i]=v-alpha*prev; prev=v;
    }
    cursor+=block;
    float power=0;
    for(unsigned i=0;i<taps-1;i++)power+=x[i]*x[i];
    float inEnergy=0,outEnergy=0;
    // Do not train on a competing talker. Slow down after convergence.
    const float step=age<12 ? .42f : poor>1 ? .035f : .105f;
    for(unsigned i=0;i<block;i++) {
      const float newest=x[i+taps-1];
      power+=newest*newest;
      float prediction=0;
      #pragma GCC unroll 8
      for(unsigned j=0;j<taps;j++)prediction+=w[j]*x[i+j];
      const float y=mic[i];
      const float error=y-alpha*previousMic-prediction;
      previousMic=y;
      previousOut=std::clamp(error+alpha*previousOut,-32768.f,32767.f);
      buf->residual[i]=int16_t(previousOut);
      inEnergy+=y*y; outEnergy+=previousOut*previousOut;
      if (!(i&1) && power>100000.f) {
        const float k=step*std::clamp(error,-480.f,480.f)/(power+500000.f);
        #pragma GCC unroll 8
        for(unsigned j=0;j<taps;j++) w[j]+=k*x[i+j];
      }
      power-=x[i]*x[i];
    }
    ++processed; ++age;
    if (!std::isfinite(outEnergy) || outEnergy>9*(inEnergy+100000)) {
      reset();emit(mic,block);return;
    }
    // Preserve the unmodified signal if subtraction adds energy.
    removed=outEnergy<inEnergy ? unsigned(100.f*(1.f-sqrtf(outEnergy/inEnergy))) : 0;
    poor=removed<20 && inEnergy>block*400.f ? poor+1 : 0;
    emit(outEnergy<inEnergy?buf->residual:mic,block);
  }
};
}
