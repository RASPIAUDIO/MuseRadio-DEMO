#pragma once
#include <atomic>
#include <cstring>
#include <cstdint>

namespace MnBt {
// Decoder callback is the sole producer. Only the I2S task retires blocks.
// A new stream gets a new ticket even when pause/resume occurs in one tick.
constexpr unsigned capacity=64, blockBytes=1024;
// Wait for a bounded amount of *audio*, not a fixed number of callbacks.
// The SBC decoder can return anything from one frame to a burst of frames.
// Include one large callback (up to 1152 frames at 44.1 kHz) in the target.
// The first batch can arrive at t=0, ahead of the following callbacks.
constexpr unsigned reserveMs=136, maxPrimeMs=140;
struct Block {
  uint32_t ticket, at;
  unsigned size;
  alignas(4) uint8_t bytes[blockBytes];
};
struct Queue {
  Block slots[capacity];
  std::atomic<uint32_t> head{0}, tail{0}, lost{0};
  void push(uint32_t ticket, uint32_t now, const uint8_t* src, unsigned n) {
    if(!ticket || !n || n%4 || !src) return;
    while(n) {
      auto h=head.load(std::memory_order_relaxed);
      if(h-tail.load(std::memory_order_acquire)>=capacity) { ++lost; return; }
      auto& b=slots[h%capacity];
      b.ticket=ticket; b.at=now; b.size=n>blockBytes?blockBytes:n;
      memcpy(b.bytes,src,b.size);
      head.store(h+1,std::memory_order_release);
      n-=b.size; src+=b.size;
    }
  }
  Block* peek() {
    const auto t=tail.load(std::memory_order_relaxed);
    return t==head.load(std::memory_order_acquire)?nullptr:&slots[t%capacity];
  }
  // Consumer only. A producer cannot overwrite any of the published slots
  // below until we advance tail. Never count the next transport's bytes.
  bool primed(uint32_t ticket,unsigned hz,uint32_t now) const {
    const auto t=tail.load(std::memory_order_relaxed);
    const auto length=head.load(std::memory_order_acquire)-t;
    if(!length || !hz || slots[t%capacity].ticket!=ticket) return false;
    if(now-slots[t%capacity].at>=maxPrimeMs) return true;
    unsigned frames=0;
    for(unsigned i=0;i<length;++i) {
      const auto& b=slots[(t+i)%capacity];
      if(b.ticket!=ticket) return false;
      frames+=b.size/4;
      // Keep space for the next burst even with unusually small callbacks.
      if(frames*1000>=hz*reserveMs || i+1>=capacity*3/4) return true;
    }
    return false;
  }
  void pop() { tail.fetch_add(1,std::memory_order_release); }
};
// A2DP delivers signed 16-bit stereo PCM. Read both channels, including
// anti-phase stereo, and ignore digital silence and sub-quantization noise.
inline bool hasSignal(const Block& b) {
  for(unsigned i=0;i+1<b.size;i+=2) {
    int16_t sample;
    memcpy(&sample,b.bytes+i,sizeof(sample));
    if(sample>3 || sample<-3) return true;
  }
  return false;
}
inline unsigned rateFor(unsigned mask) { return mask==2?44100:mask==1?48000:0; }
inline int toPercent(int x) { return (x*100+63)/127; }
inline int toRaw(int x) { return (x*127+50)/100; }
inline bool due(uint32_t now,uint32_t end) { return int32_t(now-end)>=0; }
inline bool expired(uint32_t now,uint32_t at) { return now-at>480; }
inline bool canConsume(const Block& b,uint32_t active,uint32_t now) {
  return active && b.ticket==active && !expired(now,b.at);
}
}
