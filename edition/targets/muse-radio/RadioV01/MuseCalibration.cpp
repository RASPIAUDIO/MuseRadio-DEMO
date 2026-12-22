// On-device speaker calibration for Muse Radio.
#if ENABLE_MUSE_LMS
#include "MuseCalibration.h"
#include "AudioModeController.h"
#include "MuseHA.h"
#include "MuseDuplex.h"
#include "MuseTransition.h"
#include "UsbAudioService.h"
#include "esp_heap_caps.h"
#include "nvs.h"
#include <atomic>
#include <mutex>
#include <new>
#include <cstring>

namespace MuseRoom {
namespace {
std::atomic<uint8_t> stored{0},live{0};
std::atomic<bool> active{false};
std::mutex reader,io;
struct Capture {
  Analysis analysis;
  int16_t wave[4800], windowData[2*4800];
  unsigned rate,period,tx,fill,started,generation;
  int level,pass;
  bool idle;
};
Capture* session=nullptr;
Report report;
void finish(Status state) {
  report.state=state;
  active=false;
}
bool busy() {
  return MuseMix::tone.load() || MuseHA::active() || MuseHA::needsClock() ||
      MuseDuplex::control.mode!=MuseDuplex::Mode::Off || usbMicInUse();
}
void release() {
  if(!session) return;
  session->~Capture();
  heap_caps_free(session);
  session=nullptr;
}
}
bool running() { return active.load(); }
Trim saved() { return Trim::decode(stored.load()); }
Trim effective() { return Trim::decode(live.load()); }
void preview(Trim value) { live=value.packed(); }
void load() {
  nvs_handle_t config;
  uint8_t value=0;
  if(nvs_open("muse_audio",NVS_READONLY,&config)==ESP_OK) {
    if(nvs_get_u8(config,"room_v1",&value)!=ESP_OK) value=0;
    nvs_close(config);
  }
  stored=Trim::decode(value).packed();
  preview(saved());
}
bool persist(Trim value) {
  if(!value.valid() || running()) return false;
  nvs_handle_t config;
  if(nvs_open("muse_audio",NVS_READWRITE,&config)!=ESP_OK) return false;
  const bool ok=nvs_set_u8(config,"room_v1",value.packed())==ESP_OK && nvs_commit(config)==ESP_OK;
  nvs_close(config);
  if(ok) stored=value.packed();
  preview(saved());
  return ok;
}
void interrupt(Status reason) {
  if(!running()) return;
  std::lock_guard<std::mutex> lock(io);
  if(running()) finish(reason);
}
// Only the panel starts, releases or persists a session. The monitor may
// still be scoring a completed window, so retire it under the reader lock.
void cancel() {
  std::lock_guard<std::mutex> readLock(reader);
  std::lock_guard<std::mutex> lock(io);
  finish(Status::Idle);
  release();
  preview(saved());
}
Report start(unsigned rate,int volume) {
  cancel();
  if(!supported(rate)) return {Status::Clock};
  if(volume<20 || volume>45) return {Status::Level};
  if(busy()) return {Status::Busy};
  auto* p=heap_caps_malloc(sizeof(Capture),MALLOC_CAP_8BIT|MALLOC_CAP_SPIRAM);
  if(!p) return {Status::Memory};
  auto* c=new(p) Capture{};
  c->analysis.init(rate);
  c->rate=rate;c->period=rate/10;c->level=volume;c->pass=-1;
  makePeriod(c->wave,rate);
  c->generation=audioModeGeneration();
  c->started=millis();
  c->idle=c->started-MuseMix::lastProgram.load()>180;
  std::lock_guard<std::mutex> lock(io);
  session=c;
  report={Status::Running};
  active=true;
  return report;
}
Report poll(int volume) {
  if(running() && busy()) interrupt(Status::Busy);
  std::lock_guard<std::mutex> readLock(reader);
  std::lock_guard<std::mutex> lock(io);
  if(running()) {
    if(volume!=session->level) finish(Status::Level);
    else if(millis()-session->started>8500 || session->generation!=audioModeGeneration()) finish(Status::Clock);
    else if(session->tx>=ticks*session->period) {
      auto& a=session->analysis;
      finish(a.decide(report.proposed));
      printf("[room] state=%u periods=%u/%u cuts=%u/%u\n",unsigned(report.state),
             a.trials[0].count,a.trials[1].count,report.proposed.low,report.proposed.mid);
    }
  }
  if(!running()) release();
  return report;
}
bool render(uint32_t rate,int32_t* stereo,size_t frames,bool idle) {
  if(!running()) return false;
  std::lock_guard<std::mutex> lock(io);
  if(!running()) return false;
  Capture& c=*session;
  if(idle!=c.idle || rate!=c.rate || c.generation!=audioModeGeneration() ||
     millis()-c.started>8500 || MuseMix::tone.load()) {
    finish(Status::Clock);
    return false;
  }
  for(size_t i=0;i<frames;++i) {
    const unsigned f=c.tx++;
    int32_t value=0;
    if(f<ticks*c.period)
      value=int32_t(float(c.wave[f%c.period])*65536.f*envelope(f,c.period));
    stereo[i*2]=stereo[i*2+1]=value;
  }
  report.progress=uint8_t(std::min(100u,100*c.tx/(ticks*c.period)));
  return true;
}
void input(uint32_t rate,const uint8_t* stereo,size_t bytes) {
  if(!running()) return;
  std::lock_guard<std::mutex> readLock(reader);
  std::unique_lock<std::mutex> lock(io);
  if(!running()) return;
  Capture& c=*session;
  if(rate!=c.rate) { finish(Status::Clock); return; }
  const int pass=window(c.tx/c.period);
  if(c.pass!=pass) { c.fill=0;c.pass=pass; }
  if(pass<0) return;
  // Only 100 ms of local PCM is retained. The next block overwrites it.
  // Never hold the playback lock while evaluating spectral bins.
  while(bytes>=4) {
    const auto frames=std::min<unsigned>(bytes/4,c.period-c.fill);
    memcpy(c.windowData+c.fill*2,stereo,4*frames);
    c.fill+=frames;
    stereo+=4*frames; bytes-=4*frames;
    if(c.fill==c.period) {
      c.fill=0;
      lock.unlock();
      c.analysis.accept(pass,c.windowData);
      lock.lock();
      if(!running()) return;
    }
  }
}
}
#endif
