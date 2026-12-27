#pragma once
#include <atomic>
#include <cstring>
#include <cstdint>

namespace MnBt {
// Decoder callback is the sole producer. Only the I2S task retires blocks.
// A new stream gets a new ticket even when pause/resume occurs in one tick.
constexpr unsigned capacity=64, blockBytes=1024;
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
  void pop() { tail.fetch_add(1,std::memory_order_release); }
};
inline unsigned rateFor(unsigned mask) { return mask==2?44100:mask==1?48000:0; }
inline int toPercent(int x) { return (x*100+63)/127; }
inline int toRaw(int x) { return (x*127+50)/100; }
inline bool due(uint32_t now,uint32_t end) { return int32_t(now-end)>=0; }
inline bool expired(uint32_t now,uint32_t at) { return now-at>480; }
inline bool canConsume(const Block& b,uint32_t active,uint32_t now) {
  return active && b.ticket==active && !expired(now,b.at);
}
}
