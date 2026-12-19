#pragma once
// Bounded ESPHome Native API wire subset. Field numbers from
// esphome/components/api/api.proto. No allocation based on packet lengths.
#include <cstdint>
#include <cstring>
#include <cstddef>
namespace MuseHA {
struct Packet {
  uint8_t* p;
  size_t cap, n=0;
  bool valid=true;
  void raw(const void* src,size_t len) {
    if (!valid || len>cap-n) { valid=false; return; }
    if (len) memcpy(p+n,src,len);
    n+=len;
  }
  void var(uint32_t v) {
    do {
      uint8_t b=(v&127)|(v>127?128:0);
      raw(&b,1);
      v >>= 7;
    } while (v);
  }
  void number(unsigned field,uint32_t v) { var(field*8); var(v); }
  void key(unsigned field,uint32_t v) { var(field*8+5); raw(&v,4); }
  void bytes(unsigned field,const void* src,size_t len) {
    var(field*8+2); var(len); raw(src,len);
  }
  void text(unsigned field,const char* s) { bytes(field,s,strlen(s)); }
  void pair(const char* key,const char* value) {
    uint8_t buf[320];
    Packet sub{buf,sizeof(buf)};
    sub.text(1,key); sub.text(2,value);
    if (!sub.valid) valid=false;
    else bytes(2,buf,sub.n);
  }
};
struct Fields {
  const uint8_t* p;
  size_t left;
  const uint8_t* data=nullptr;
  size_t len=0;
  uint32_t number=0, field=0, wire=0;
  bool valid=true;
  bool var(uint32_t& v) {
    v=0;
    for (unsigned shift=0;shift<=28 && left;shift+=7) {
      uint8_t b=*p++; --left;
      if (shift==28 && b>15) return false;
      v|=uint32_t(b&127)<<shift;
      if (!(b&128)) return true;
    }
    return false;
  }
  bool next() {
    if (!left || !valid) return false;
    uint32_t tag;
    if (!var(tag) || tag<8) return valid=false;
    field=tag>>3; wire=tag&7;
    number=0; data=nullptr; len=0;
    if (!wire) return valid=var(number);
    if (wire==2) {
      uint32_t length;
      if (!var(length)) return valid=false;
      len=length;
    } else if (wire==5) len=4;
    else if (wire==1) len=8;
    else return valid=false;
    if (len>left) return valid=false;
    data=p; p+=len; left-=len;
    if (wire==5) memcpy(&number,data,4);
    return true;
  }
  bool equals(const char* s) const {
    return wire==2 && strlen(s)==len && !memcmp(data,s,len);
  }
  void copy(char* out,size_t cap) const {
    size_t take=len<cap?len:cap-1;
    if (take) memcpy(out,data,take);
    out[take]=0;
  }
};
}
