#pragma once
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <algorithm>
#include "MuseHA.h"
namespace MuseHA {
// A display cache. HA owns timers, including pause, expiry and cancellation.
struct Timers {
  struct Timer {
    char id[65]{},name[49]{};
    uint32_t total=0,left=0,stamp=0;
    bool running=false;
    uint32_t remaining(uint32_t now) const {
      unsigned elapsed=running?(now-stamp)/1000:0;
      return left>elapsed?left-elapsed:0;
    }
  } slots[8];
  unsigned count() const {
    unsigned n=0;
    for (auto& s:slots) if (*s.id) ++n;
    return n;
  }
  bool update(unsigned type,const char* id,const char* label,uint32_t total,uint32_t left,bool active,uint32_t now) {
    if (!*id || strlen(id)>=sizeof(slots[0].id) || type>3) return false;
    Timer* t=nullptr;
    for(auto& s:slots) {
      if (!strcmp(id,s.id)) { t=&s; break; }
      if (!t && !*s.id) t=&s;
    }
    if (type>=2) {
      if (t) *t={};
      return type==3;
    }
    if (!t) return false;
    strcpy(t->id,id);
    if (*label || !t->name[0]) snprintf(t->name,sizeof(t->name),"%.48s",*label?label:"Timer");
    for (char& ch:t->name) if (uint8_t(ch)<32 && ch) ch=' ';
    // A partial update may omit total_seconds. Keep the known duration.
    if (total || type==0) t->total=total;
    if (t->total && t->total<left) t->total=left;
    t->left=left; t->stamp=now; t->running=active;
    return false;
  }
  bool draw(uint32_t now,char* out,size_t cap,bool armed,TimerGauge& gauge) const {
    gauge={};
    const Timer* best=nullptr;
    for (auto& t:slots) if (*t.id && (!best || (t.running!=best->running ? t.running :
        t.remaining(now)<best->remaining(now)))) best=&t;
    if (!best) return false;
    unsigned n=best->remaining(now), extra=count()-1;
    if (best->total) {
      // Interpolate between HA events without rounding the countdown down early.
      const uint64_t duration=uint64_t(best->total)*1000;
      const uint64_t delta=best->running ? uint32_t(now-best->stamp) : 0;
      const uint64_t elapsed=uint64_t(best->total-best->left)*1000+delta;
      gauge.state=best->running ? TimerGauge::Running : TimerGauge::Paused;
      gauge.permille=uint16_t(std::min(duration,elapsed)*1000/duration);
    }
    char suffix[14]{};
    if (extra) snprintf(suffix,sizeof(suffix)," +%u",extra);
    // Keep digits first, even with a long UTF-8 name or a paused timer.
    snprintf(out,cap,"%s%s%02u:%02u%s %.12s",armed?"MIC ":"",best->running?"":"II ",
             n/60,n%60,suffix,best->name);
    return true;
  }
};
// 16 kHz mono. Smooth attenuation on the current audio clock. No codec,
// volume, mute or transport changes, even when playback is interrupted.
struct Overlay {
  const int16_t* pcm=nullptr;
  unsigned size=0,pos=0,frac=0,progress=0,tail=0;
  bool done() const { return !pcm; }
  static int32_t clamp(int64_t v) {
    return v>INT32_MAX?INT32_MAX:v<INT32_MIN?INT32_MIN:int32_t(v);
  }
  void mix(uint32_t hz,int32_t* stereo,size_t frames,bool idle) {
    if (hz<8000 || hz>192000) return;
    if (idle) memset(stereo,0,frames*8);
    for (size_t i=0;i<frames && pcm;i++) {
      int32_t sample=0;
      int gain=32768;
      if (progress<1920) gain-=progress*29492/1920;
      else if (pos<size) {
        gain=3276;
        int a=pcm[pos],b=pcm[std::min(pos+1,size-1)];
        sample=(a+int(int64_t(b-a)*frac/hz))*49152;
      } else gain=3276+tail*29492/5600;
      for (unsigned j=2*i;j<=2*i+1;++j)
        stereo[j]=clamp((int64_t(stereo[j])*gain)/32768+sample);
      frac+=16000;
      while (frac>=hz && pcm) {
        frac-=hz;
        if (progress<1920) ++progress;
        else if (pos<size) ++pos;
        else if (++tail>=5600) pcm=nullptr;
      }
    }
  }
};
struct Preroll {
  static constexpr unsigned capacity=24000;
  int16_t samples[capacity]{};
  unsigned n=0,head=0;
  void add(int16_t v) {
    samples[head]=v; head=(head+1)%capacity;
    if(n<capacity) ++n;
  }
  unsigned copy(int16_t* dst) const {
    unsigned k=n==capacity?head:0;
    memcpy(dst,samples+k,(n-k)*2);
    memcpy(dst+n-k,samples,k*2);
    return n;
  }
};
struct Wave {
  static unsigned u16(const uint8_t* d) { return d[0]+unsigned(d[1])*256; }
  static unsigned u32(const uint8_t* d) { return u16(d)|(u16(d+2)<<16); }
  int16_t* out;
  unsigned max,n=0,phase=0;
  bool append(const uint8_t* d,size_t len,unsigned hz,unsigned channels) {
    if ((channels!=1 && channels!=2) || hz<8000 || hz>96000 || len%(channels*2)) return false;
    for (;len;len-=channels*2,d+=channels*2) {
      int32_t x=int16_t(u16(d));
      if (channels==2) x=(x+int16_t(u16(d+2)))/2;
      phase+=16000;
      while (phase>=hz) {
        if (n>=max) return false;
        out[n++]=x; phase-=hz;
      }
    }
    return true;
  }
  bool wav(const uint8_t* d,size_t len) {
    if (len<12 || memcmp(d,"RIFF",4) || memcmp(d+8,"WAVE",4)) return false;
    unsigned hz=0,ch=0;
    d+=12; len-=12;
    while(len>=8) {
      unsigned bytes=u32(d+4);
      len-=8;
      if (!memcmp(d,"data",4)) {
        if (bytes==0xffffffff || bytes==0 || bytes>=0x7fff0000) bytes=len;
        return bytes && bytes<=len && append(d+8,bytes,hz,ch);
      }
      if (bytes>len || bytes+(bytes&1)>len) return false;
      if (!memcmp(d,"fmt ",4)) {
        if (bytes<16 || u16(d+8)!=1 || u16(d+22)!=16) return false;
        ch=u16(d+10); hz=u32(d+12);
      }
      bytes+=bytes&1; d+=8+bytes; len-=bytes;
    }
    return false;
  }
};
}
