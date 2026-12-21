#if ENABLE_MUSE_LMS
#include <Arduino.h>
#include <WebServer.h>
#include <LittleFS.h>
#include <esp_heap_caps.h>
#include <esp_random.h>
#include <mbedtls/base64.h>
#include <memory>
#include <algorithm>
#include "MuseStartup.h"

extern bool museDecodeStartup(const uint8_t*,size_t,uint16_t*);
namespace MuseStartup {
namespace {
constexpr char path[]="/startup.img";
constexpr char staged[]="/startup.tmp";
constexpr size_t limit=48*1024, chunk=1536, reserve=64*1024;
struct Header { uint32_t magic, length, crc; };
constexpr uint32_t magic=0x31474d49; // IMG1
using Bytes=std::unique_ptr<uint8_t,decltype(&free)>;
Bytes buffer(size_t n) {
  return Bytes(static_cast<uint8_t*>(heap_caps_malloc(n,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)),free);
}
uint32_t checksum(const uint8_t* data,size_t n) {
  uint32_t c=~0u;
  while(n--) {
    c ^= *data++;
    for (int j=0;j<8;++j) c=(c>>1)^((c&1)?0xedb88320u:0);
  }
  return ~c;
}

bool header(File& f,Header& h) {
  return f && f.read(reinterpret_cast<uint8_t*>(&h),sizeof h)==sizeof h &&
    h.magic==magic && h.length>=32 && h.length<=limit && f.size()==sizeof h+h.length;
}
Bytes readImage(const char* name,Header& h) {
  File f=LittleFS.open(name,"r");
  if (header(f,h)) {
    auto b=buffer(h.length);
    if (b && f.read(b.get(),h.length)==h.length && checksum(b.get(),h.length)==h.crc) return b;
  }
  return Bytes(nullptr,free);
}
Bytes decode(const uint8_t* p,size_t n) {
  if (n<32 || p[0]!=255 || p[1]!=216 || p[n-2]!=255 || p[n-1]!=217) return Bytes(nullptr,free);
  auto pixels=buffer(320*240*sizeof(uint16_t));
  if (pixels && !museDecodeStartup(p,n,reinterpret_cast<uint16_t*>(pixels.get()))) pixels.reset();
  return pixels;
}
bool space(size_t n) {
  return LittleFS.totalBytes()>=LittleFS.usedBytes()+n+sizeof(Header)+reserve;
}
bool save(const Header& h,const uint8_t* p) {
  if (!space(h.length)) return false;
  File f=LittleFS.open(staged,"w");
  if (!f) return false;
  bool written=f.write(reinterpret_cast<const uint8_t*>(&h),sizeof h)==sizeof h &&
               f.write(p,h.length)==h.length;
  f.close();
  Header test{};
  // LittleFS rename replaces the old file atomically. Never remove it first.
  if (written && readImage(staged,test) && test.crc==h.crc && test.length==h.length &&
      LittleFS.rename(staged,path)) return true;
  LittleFS.remove(staged);
  return false;
}

// Only the serialized System service writes this state. Keep incomplete
// transfers off flash and never accept a chunk for another browser session.
Bytes pending(nullptr,free);
Header target{};
uint32_t token=0, touched=0;
size_t received=0;
bool number(const String& s,uint32_t& result) {
  if (!s.length() || s.length()>10) return false;
  uint64_t value=0;
  for (size_t j=0;j<s.length();++j) {
    if (s[j]<'0' || s[j]>'9') return false;
    value=value*10+(s[j]-'0');
  }
  result=uint32_t(value);
  return value==result;
}
void info(WebServer& web) {
  Header h{};
  if (LittleFS.exists(path)) {
    File f=LittleFS.open(path,"r");
    if (!header(f,h)) h={};
  }
  web.send(200,"application/json",String("{\"size\":")+h.length+",\"crc\":"+h.crc+"}");
}
}
uint16_t* load() {
  if (LittleFS.exists(staged)) LittleFS.remove(staged);
  if (!LittleFS.exists(path)) return nullptr;
  Header h{};
  auto b=readImage(path,h);
  return b ? reinterpret_cast<uint16_t*>(decode(b.get(),h.length).release()) : nullptr;
}
void expire() {
  if (pending && uint32_t(millis()-touched)>60000) pending.reset();
}
void handle(WebServer& web) {
  auto fail=[&](int code,const char* text){ web.send(code,"text/plain",text); };
  const String op=web.arg("op");
  if (op=="info") return info(web);
  if (op=="reset") {
    pending.reset();
    if (LittleFS.exists(path) && !LittleFS.remove(path)) return fail(500,"Could not restore the logo.");
    return info(web);
  }
  uint32_t size=0,crc=0,id=0,offset=0;
  if (op=="read") {
    Header h{};
    File f=LittleFS.open(path,"r");
    if (!header(f,h) || !number(web.arg("crc"),crc) || crc!=h.crc ||
        !number(web.arg("offset"),offset) || offset>=h.length)
      return fail(409,"Reload the saved image.");
    const size_t n=std::min<size_t>(h.length-offset,chunk);
    auto bytes=buffer(chunk+2049);
    size_t written=0;
    if (!bytes || !f.seek(sizeof h+offset) || f.read(bytes.get(),n)!=n ||
        mbedtls_base64_encode(bytes.get()+chunk,2049,&written,bytes.get(),n))
      return fail(500,"Cannot read the startup image.");
    web.send(200,"application/json",String("{\"data\":\"")+reinterpret_cast<char*>(bytes.get()+chunk)+"\"}");
    return;
  }
  if (op=="start") {
    if (!number(web.arg("size"),size) || size<32 || size>limit || !number(web.arg("crc"),crc))
      return fail(400,"Expected a JPEG up to 48 KiB.");
    if (!space(size)) return fail(507,"Not enough storage on the radio. The previous image is unchanged.");
    pending=buffer(size);
    if (!pending) return fail(503,"Radio busy. Try again.");
    target={magic,size,crc};
    received=0; token=esp_random(); touched=millis();
    web.send(200,"application/json",String("{\"id\":")+token+"}");
    return;
  }
  if (!pending || !number(web.arg("id"),id) || id!=token)
    return fail(409,"Upload expired or replaced. Try again.");
  if (op=="part") {
    String data=web.arg("data");
    size_t n=0;
    if (!number(web.arg("offset"),offset) || offset!=received || !data.length() ||
        data.length()>2048 || received>=target.length)
      return fail(400,"Invalid image chunk.");
    data.replace('-','+'); data.replace('_','/');
    const size_t need=std::min<size_t>(chunk,target.length-received);
    if (mbedtls_base64_decode(pending.get()+received,need,&n,
        reinterpret_cast<const uint8_t*>(data.c_str()),data.length()) || n!=need)
      return fail(400,"Incomplete image chunk.");
    received+=n; touched=millis();
    web.send(200,"application/json",String("{\"next\":")+uint32_t(received)+"}");
    return;
  }
  if (op!="finish") return fail(400,"Unknown image operation.");
  auto input=std::move(pending);
  if (received!=target.length || checksum(input.get(),received)!=target.crc ||
      !decode(input.get(),received)) return fail(422,"Expected a complete 320 × 240 JPEG.");
  if (!save(target,input.get())) return fail(507,"Could not save. The previous image is unchanged.");
  info(web);
}
}
#endif
