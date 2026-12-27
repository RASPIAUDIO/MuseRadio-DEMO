#pragma once
#include <stdint.h>

namespace MnLight {
enum State { Idle, Setup, Radio, Airplay, Sendspin, Lms, Error, Update, Processing, Reply, Bluetooth };
inline const char* name(State s) {
  static const char* const names[]={"idle","wifi","radio","airplay","sendspin","lms","error","update","processing","reply","bluetooth"};
  return names[s];
}
inline uint32_t color(State s, unsigned percent, uint32_t ms) {
  static constexpr uint32_t rgb[]={0,0xff5000,0x00ff00,0x003cff,0xae00ff,0x00ffff,0xff0000,0xffffff,0xdf00ff,0xffcd00,0x0080ff};
  if (!percent || (s==Setup && ms%1000>=500)) return 0;
  unsigned level=(percent*255+50)/100;
  if (s==Update || s==Processing) {
    const unsigned t=ms%1600;
    level=(level*(t<800?t:1600-t)+400)/800;
  }
  uint32_t result=0;
  for(unsigned shift=0;shift<24;shift+=8)
    result|=((((rgb[s]>>shift)&255)*level+127)/255)<<shift;
  return result;
}
inline uint32_t grb(uint32_t rgb) {
  return ((rgb & 0x00ff00)<<8) | ((rgb & 0xff0000)>>8) | (rgb & 255);
}
}
