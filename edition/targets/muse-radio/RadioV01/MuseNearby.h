#pragma once
#include <stdint.h>
#include <string.h>
#include <stddef.h>

namespace MuseNearby {
enum class Route : uint8_t { Both, LeftRight, RightLeft };
inline const char* label(Route r) {
  return r==Route::LeftRight?"Left / Right":r==Route::RightLeft?"Right / Left":"Mono / Mono";
}
inline Route next(Route r) { return Route((unsigned(r)+1)%3); }

// The server copies the remote frames synchronously. Then store the local
// channel in those same delay slots. The two sides switch at the same sample.
inline void pack(int16_t* ring,size_t capacity,size_t pos,const int32_t* pcm,
                 size_t n,Route route,bool remote) {
  const bool right=remote ? route==Route::LeftRight : route==Route::RightLeft;
  const size_t channel=right?1:0;
  for(size_t i=0;i<n;++i) {
    if(route==Route::Both) {
      ring[pos*2]=int16_t(pcm[i*2]>>16);
      ring[pos*2+1]=int16_t(pcm[i*2+1]>>16);
    } else {
      ring[pos*2]=ring[pos*2+1]=int16_t(pcm[i*2+channel]>>16);
    }
    if(++pos==capacity) pos=0;
  }
}

inline bool validId(const char* id) {
  return strlen(id)==43 &&
         strspn(id,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789_-")==43;
}
inline uint32_t ticket(const char* p) {
  uint32_t value=0;
  for(int i=0;i<8;i++) {
    unsigned c=uint8_t(p[i]);
    if(c>='0' && c<='9') c-='0';
    else if(c>='A' && c<='F') c=c-'A'+10;
    else return 0;
    value=value*16+c;
  }
  return value;
}

// A fresh reply to a LAN discovery query grants no access by itself.
// Only a matching unicast selection can reserve one server for this speaker.
struct Offer {
  uint32_t ip{}, nonce{}, seen{};
  bool matches(uint32_t from,uint32_t candidate,uint32_t now) const {
    return candidate && ip==from && nonce==candidate && uint32_t(now-seen)<5000;
  }
};
struct Guest {
  char id[44]{};
  uint32_t started{};
  bool pending(uint32_t now) const { return id[0] && uint32_t(now-started)<25000; }
  bool allows(const char* peer,uint32_t now,bool playing) const {
    return id[0] && (playing || pending(now)) && !strcmp(id,peer);
  }
  void set(const char* peer,uint32_t now) {
    memcpy(id,peer,44);
    started=now;
  }
};
} // namespace MuseNearby
