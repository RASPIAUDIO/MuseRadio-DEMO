#pragma once
#include <atomic>
#include <stdint.h>
#include <stddef.h>

namespace MuseMix {
inline std::atomic<bool> enabled{true}, analog{false}, tone{false};
inline std::atomic<uint32_t> lastProgram{0}, lastRadioSignal{0}, toneFrames{0};
inline std::atomic<int> leaving{-1};
inline std::atomic<int> lastSource{-1};

// Fade through silence, never run two decoders or replay an old network buffer.
// The audio owner advances the envelope. Control tasks only publish a request.
struct Envelope {
  int previous=-1, position=0;
  void process(int source,uint32_t rate,int32_t* pcm,size_t frames,bool on,bool down) {
    const int duration=rate/20; // 50 ms
    if (!duration) return;
    if (source!=previous) position=previous<0?duration:0;
    previous=source;
    if (!on) { position=duration; return; }
    if (!down && position==duration) return;
    if (position>duration) position=duration;
    for (size_t i=0;i<frames;i++) {
      if (!down && position>=duration) break;
      if (down && position>0) --position;
      const int g=position*32768/duration;
      for(int c=0;c<2;c++) pcm[2*i+c]=int32_t((int64_t(pcm[2*i+c])*g)>>15);
      if(!down) ++position;
    }
  }
};

// One timeline shared by the program and idle output paths. No allocation,
// filesystem or network dependency, even if a station stalls indefinitely.
inline void bell(uint32_t rate,int32_t* pcm,size_t frames) {
  if (!rate) return;
  // One period of sin(x) + 0.15*sin(2*x), peak scaled to fit Q15.
  // Never run trigonometric argument reduction on the S3 audio task.
  static constexpr int16_t wave[256]={
    0,701,1401,2100,2797,3491,4181,4867,5548,6224,6893,7555,8210,8856,9493,10121,
    10739,11347,11942,12527,13098,13657,14203,14735,15253,15756,16243,16716,17172,17612,18036,18443,
    18833,19206,19561,19898,20218,20520,20803,21068,21315,21543,21754,21945,22119,22274,22411,22530,
    22631,22714,22779,22827,22858,22872,22868,22848,22812,22760,22692,22609,22510,22397,22270,22128,
    21973,21805,21623,21430,21224,21007,20778,20539,20289,20030,19761,19483,19196,18901,18598,18287,
    17970,17646,17316,16979,16638,16291,15940,15584,15225,14862,14495,14125,13753,13378,13001,12622,
    12241,11859,11476,11092,10707,10321,9935,9549,9162,8776,8390,8003,7618,7232,6847,6462,
    6078,5695,5312,4929,4547,4166,3785,3405,3025,2646,2267,1889,1511,1133,755,378,
    0,-378,-755,-1133,-1511,-1889,-2267,-2646,-3025,-3405,-3785,-4166,-4547,-4929,-5312,-5695,
    -6078,-6462,-6847,-7232,-7618,-8003,-8390,-8776,-9162,-9549,-9935,-10321,-10707,-11092,-11476,-11859,
    -12241,-12622,-13001,-13378,-13753,-14125,-14495,-14862,-15225,-15584,-15940,-16291,-16638,-16979,-17316,-17646,
    -17970,-18287,-18598,-18901,-19196,-19483,-19761,-20030,-20289,-20539,-20778,-21007,-21224,-21430,-21623,-21805,
    -21973,-22128,-22270,-22397,-22510,-22609,-22692,-22760,-22812,-22848,-22868,-22872,-22858,-22827,-22779,-22714,
    -22631,-22530,-22411,-22274,-22119,-21945,-21754,-21543,-21315,-21068,-20803,-20520,-20218,-19898,-19561,-19206,
    -18833,-18443,-18036,-17612,-17172,-16716,-16243,-15756,-15253,-14735,-14203,-13657,-13098,-12527,-11942,-11347,
    -10739,-10121,-9493,-8856,-8210,-7555,-6893,-6224,-5548,-4867,-4181,-3491,-2797,-2100,-1401,-701,
  };
  const uint32_t period=rate*2, second=rate*42/100;
  const uint32_t attack=rate/100, end=rate*39/100;
  if (!attack) return;
  uint32_t pos=toneFrames.fetch_add(frames)%period;
  // Phase accumulators use modulo-2^32 arithmetic, restarted at each note.
  const uint32_t low=(uint64_t(660)<<32)/rate, high=(uint64_t(880)<<32)/rate;
  for(size_t i=0;i<frames;i++) {
    const bool first=pos<second;
    const uint32_t x=first?pos:pos-second;
    const uint32_t phase=x*(first?low:high);
    const int32_t gain=x>=end?0:x<attack?(x*32768)/attack:((end-x)*32768)/(end-attack);
    pcm[2*i]=pcm[2*i+1]=gain*wave[phase>>24];
    if (++pos==period) pos=0;
  }
}
}
