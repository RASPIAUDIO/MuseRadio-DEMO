#pragma once
#include <cstdint>
#include <cstddef>
namespace MuseWake {
// Off, Okay Nabu, Hey Mycroft, Hey Jarvis. Action 0 = Assist, 1..3 = presets, 4 = pause.
// Stop 0 = disabled, 1 = during an automatic Assist turn, 2 = also during playback.
constexpr bool valid(unsigned w,unsigned a,unsigned s,unsigned level=0,unsigned verify=0) { return w<=3 && a<=4 && s<=2 && level<=2 && verify<=1 && (!verify || (w && !a)); }
constexpr unsigned pack(unsigned w,unsigned a,unsigned s,unsigned level=0,unsigned verify=0) { return w|(a<<4)|(s<<8)|(level<<12)|(verify<<16); }
constexpr unsigned keyword(unsigned c) { return c&15; }
constexpr unsigned action(unsigned c) { return (c>>4)&15; }
constexpr unsigned stop(unsigned c) { return (c>>8)&15; }
constexpr unsigned level(unsigned c) { return (c>>12)&15; }
constexpr unsigned verify(unsigned c) { return (c>>16)&1; }
constexpr bool follow(unsigned c) { return c&(1u<<17); }
constexpr bool trackPolarity(unsigned id) { return id==1 || id==3; }
// Five consecutive 30 ms inference steps. Stop is a local action only.
// Nabu uses a conservative threshold above the ESPHome Radio preset (217).
constexpr unsigned cutoff(unsigned id,unsigned level=0) {
  // Preserve B30 by default. Higher sensitivity lowers only the main threshold.
  if (id!=4 && level==1) return id==3?235:id==2?176:217;
  if (id!=4 && level==2) return id==3?212:id==2?153:176;
  return id==4 ? 128 : id==3 ? 247 : id==2 ? 190 : 232;
}
struct Scores {
  unsigned values[5]{},pos=0,total=0;
  bool push(unsigned v,unsigned cutoff) {
    total-=values[pos];
    total+=values[pos]=v;
    pos=(pos+1)%5;
    return total>=cutoff*5;
  }
};
// Conservative endpoint on 10 ms mono frames. Ignore speaker tail after ducking.
// A missed start, missing input or sustained noise must never authorize a send.
struct Endpoint {
  enum Decision { More, Send, Drop };
  unsigned frames=0, speech=0, quiet=0;
  Decision update(const int16_t* block) {
    if (++frames>=1200) return Drop;
    if (frames<=12) return More;
    unsigned level=0;
    for (unsigned i=0;i<160;i++) level+=block[i]<0 ? -int(block[i]) : int(block[i]);
    if (level>=160*110) { ++speech; quiet=0; }
    else if (++quiet>=90 && speech>=12) return Send;
    if (frames>=360 && speech<12) return Drop;
    return More;
  }
};
}
