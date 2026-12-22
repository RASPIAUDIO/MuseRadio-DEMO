#pragma once
// DSP and quality checks shared by the device and the host bench.
// No file, network, wake-word or microphone API in this layer.
#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace MuseRoom {
// Positive numbers denote attenuation, in whole dB. Bound the total even
// where the two bells overlap. Zero also means the feature is disabled.
struct Trim {
  uint8_t low = 0, mid = 0;
  bool valid() const { return low + mid <= 3; }
  bool on() const { return low || mid; }
  int packed() const { return valid() ? low | (mid << 4) : 0; }
  static Trim decode(uint8_t v) {
    Trim t{uint8_t(v & 15), uint8_t(v >> 4)};
    return t.valid() ? t : Trim{};
  }
};
enum class Status : uint8_t {
  Idle, Running, Ready, Neutral, Signal, Unstable, Busy, Jack, Level, Clock, Memory, SaveError, Bypass
};
constexpr int tones = 10;
constexpr int hz[tones] = {220,250,280,450,500,560,790,1000,1260,1590};
// From docs/acoustics/b47/mic-transfer.csv (-14 dBFS, 48 kHz), subtracting
// the B47 Balanced bell response. Each input has its own arbitrary zero.
// The last four tones estimate common gain, never a requested correction.
constexpr float desk[2][tones] = {
  {-15.48f,-13.24f,-14.19f,-13.44f,-21.78f,-20.61f,-17.42f,-13.54f,-12.96f,-15.58f},
  {-19.11f,-17.40f,-17.91f,-15.78f,-24.38f,-27.06f,-22.25f,-17.85f,-13.77f,-18.27f}
};
constexpr float pi = 3.14159265359f;
constexpr float phase[tones] = {2.898f,-.0562f,-1.9451f,-1.44f,1.8729f,.842f,-.2223f,-1.0581f,2.5176f,1.7126f};
constexpr unsigned ticks = 64;  // 100 ms per tick
constexpr unsigned edge[2] = {4,34};
constexpr unsigned duration = 25;
inline bool supported(unsigned rate) { return rate == 44100 || rate == 48000; }
inline int window(unsigned tick) {
  for (int pass=0; pass<2; ++pass)
    if (tick >= edge[pass]+5 && tick < edge[pass]+duration-1) return pass;
  return -1;
}
// Two different levels verify that each microphone follows the speaker.
// A raised cosine would also work here. A 50 ms linear ramp avoids clicks.
inline float envelope(unsigned frame, unsigned period) {
  for (int i=0;i<2;++i) {
    const unsigned k=frame-edge[i]*period;
    if (k >= duration*period) continue;
    const unsigned fade=period/2;
    return (i ? 1.f : .5f) * float(std::min(fade,std::min(k,duration*period-k)))/fade;
  }
  return 0.f;
}
inline void makePeriod(int16_t* out, unsigned rate) {
  for (unsigned n=0;n<rate/10;++n) {
    float x=0;
    for (int i=0;i<tones;++i)
      x+=std::cos((2*pi*hz[i]/rate)*n + phase[i]);
    // Peak below -18 dBFS, lower pass below -24 dBFS.
    out[n]=int16_t(std::lround(700.f*x));
  }
}
template<size_t N> inline float middle(float (&v)[N]) {
  std::sort(v,v+N);
  return (v[N/2]+v[(N-1)/2])*.5f;
}
struct Reading {
  float delta[2][2]{};
  float level[2]{};
  float phaseX[tones]{}, phaseY[tones]{};
};
struct Trial {
  static constexpr int limit=20;
  Reading rows[limit]{};
  unsigned count=0;
  float median(int ch,int band,float* spread=nullptr) const {
    float v[limit];
    for(unsigned i=0;i<count;++i) v[i]=band<0 ? rows[i].level[ch] : rows[i].delta[ch][band];
    std::sort(v,v+count);
    if(spread) *spread=v[count-1-count/5]-v[count/5];
    return v[count/2];
  }
  bool coherent() const {
    for(int t=0;t<tones;++t) {
      float x=0,y=0;
      for(unsigned i=0;i<count;++i){ x+=rows[i].phaseX[t];y+=rows[i].phaseY[t]; }
      if(x*x+y*y < .85f*count*count) return false;
    }
    return true;
  }
};
struct Analysis {
  Trial trials[2]{};
  // Two real resonators per tone at Fs/3, a measurement and an empty bin.
  struct Bin {float c,s;};
  Bin bins[2*tones]{};
  unsigned rate=0;
  void init(unsigned fs) {
    rate=fs;
    for(int i=0;i<2*tones;++i) {
      float w=6*pi*(hz[i%tones]+(i>=tones ? 10 : 0))/fs;
      bins[i]={std::cos(w),std::sin(w)};
    }
  }
  // One complete 100 ms stereo window. Keep phases separate: the two
  // capsules on the reference set nearly cancel each other around 250 Hz.
  bool accept(int pass,const int16_t* pcm) {
    if(!supported(rate) || pass<0 || pass>1 || trials[pass].count==Trial::limit) return false;
    Reading& row=trials[pass].rows[trials[pass].count];
    const unsigned n=rate/30;
    float re[tones],im[tones];
    for(int ch=0;ch<2;++ch) {
      float a[2*tones]{},b[2*tones]{},energy=0;
      unsigned zeros=0;
      for(unsigned j=0;j<n;++j) {
        const auto* p=pcm+6*j+ch;
        int sum=0;
        for(int k=0;k<6;k+=2) {
          const int v=p[k];
          if (v>32000 || v< -32000) return false;
          zeros=v ? 0 : zeros+1;
          if(zeros>=12) return false;
          sum+=v;
        }
        const float x=sum/98304.f;
        energy+=x*x;
        for(int i=0;i<2*tones;++i) {
          const float v=x+(2*bins[i].c*a[i]-b[i]);
          b[i]=a[i];a[i]=v;
        }
      }
      float db[tones],total=0;
      for(int i=0;i<tones;++i) {
        const float x=a[i]*bins[i].c-b[i],y=a[i]*bins[i].s;
        const float power=x*x+y*y;
        const int guard=i+tones;
        const float nx=a[guard]*bins[guard].c-b[guard],ny=a[guard]*bins[guard].s;
        if (!(power > .000000001f*n*n && power > 16*(nx*nx+ny*ny))) return false;
        total+=power;
        const float mag=std::sqrt(power);
        if (!ch) {re[i]=x/mag;im[i]=y/mag;}
        else {
          row.phaseX[i]=(x*re[i]+y*im[i])/mag;
          row.phaseY[i]=(y*re[i]-x*im[i])/mag;
        }
        // Undo the three-sample boxcar gain, not the microphone response.
        const float gain=(1+2*std::cos(2*pi*hz[i]/rate))/3;
        db[i]=20*std::log10(2*mag/(n*gain))-desk[ch][i];
      }
      if(!(2*total > .80f*energy*n)) return false;
      float ref[4]={db[6],db[7],db[8],db[9]};
      row.level[ch]=middle(ref);
      if(ref[3]-ref[0]>8.f) return false;
      for(int band=0;band<2;++band) {
        float v[3];
        for(int i=0;i<3;++i) v[i]=db[band*3+i]-row.level[ch];
        row.delta[ch][band]=middle(v);
        if(v[2]-v[0]>7.f) return false;
      }
    }
    // A duplicated channel or crosstalk is not a second microphone.
    if (row.phaseX[0]>.94f && row.phaseX[1]>.94f && row.phaseX[2]>.94f) return false;
    if(std::abs(row.level[0]-row.level[1])>8.f) return false;
    ++trials[pass].count;
    return true;
  }
  Status decide(Trim& result) const {
    result={};
    for(const auto& t:trials) {
      if(t.count<8) return Status::Signal;
      if(!t.coherent()) return Status::Unstable;
    }
    for(int c=0;c<2;++c) {
      const float step=trials[1].median(c,-1)-trials[0].median(c,-1);
      if(std::abs(step-6.02f)>1.5f) return Status::Unstable;
    }
    int cut[2]{};
    for(int band=0;band<2;++band) {
      float lower=20,upper=-20;
      for(int ch=0;ch<2;++ch) {
        float last=0;
        for(int pass=0;pass<2;++pass) {
          float width=0;
          const float db=trials[pass].median(ch,band,&width);
          if(!std::isfinite(db) || width>1.5f || std::abs(db)>9.f ||
             (pass && std::abs(db-last)>1.f)) return Status::Unstable;
          lower=std::min(lower,db);upper=std::max(upper,db);last=db;
        }
      }
      if(upper-lower>3.f) return Status::Unstable;
      // Use the smallest common excess, with a dead band. No boost, no
      // attempt to fill notches, and no gain from either capsule alone.
      if(lower>=1.5f) cut[band]=std::min(3,int(lower*.75f));
    }
    while(cut[0]+cut[1]>3) --cut[cut[1]>cut[0]];
    result={uint8_t(cut[0]),uint8_t(cut[1])};
    return result.on() ? Status::Ready : Status::Neutral;
  }
};
}  // namespace MuseRoom
