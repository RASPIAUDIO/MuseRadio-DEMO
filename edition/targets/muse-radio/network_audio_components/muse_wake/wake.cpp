// Based on RaspiAudio voice-activated-dove, firmware/main/wake.cpp.
// Models, licenses and upstream revisions are documented in README.md.
#include "MuseWake.h"
#include <algorithm>
#include <atomic>
#include "Echo.h"
#include <new>
#include <esp_heap_caps.h>
#include <freertos/FreeRTOS.h>
#include <freertos/queue.h>
#include <freertos/task.h>
#include <freertos/idf_additions.h>
#include "frontend_util.h"
#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/micro_resource_variable.h"
namespace MuseWake {
namespace {
alignas(16) const unsigned char okay_nabu[]={
#include "okay_nabu.inc"
};
alignas(16) const unsigned char hey_mycroft[]={
#include "hey_mycroft.inc"
};
alignas(16) const unsigned char hey_jarvis[]={
#include "hey_jarvis.inc"
};
alignas(16) const unsigned char stop[]={
#include "stop.inc"
};
const unsigned char* const weights[]={nullptr,okay_nabu,hey_mycroft,hey_jarvis,stop};
using Interpreter=tflite::MicroInterpreter;
tflite::MicroMutableOpResolver<13> ops;
FrontendState front{};
std::atomic<unsigned> sensitivity{0},score{0};
struct Model {
  alignas(16) unsigned char storage[sizeof(Interpreter)];
  Interpreter* net=nullptr;
  uint8_t* mem=nullptr;
  Scores scores{};
  unsigned id=0;
  bool select(unsigned next) {
    scores={};
    if (net && id==next) return net->Reset()==kTfLiteOk;
    if (net) { net->~Interpreter(); net=nullptr; }
    id=0;
    if (!next) return true;
    constexpr size_t bytes=40960;
    if (!mem) mem=(uint8_t*)heap_caps_aligned_alloc(16,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!mem) return false;
    auto* a=tflite::MicroAllocator::Create(mem,bytes);
    if (!a) return false;
    auto* vars=tflite::MicroResourceVariables::Create(a,16);
    if (!vars) return false;
    net=new(storage) Interpreter(tflite::GetModel(weights[next]),ops,a,vars);
    if (net->AllocateTensors()!=kTfLiteOk || net->input(0)->type!=kTfLiteInt8 ||
        net->input(0)->bytes!=120 || net->output(0)->type!=kTfLiteUInt8 ||
        net->output(0)->bytes!=1) return false;
    id=next;
    return true;
  }
  int infer(const int8_t* data) {
    if (!net) return 0;
    memcpy(net->input(0)->data.int8,data,120);
    if (net->Invoke()!=kTfLiteOk) return -1;
    return scores.push(net->output(0)->data.uint8[0],cutoff(id,sensitivity.load()));
  }
};
Model mainModel,stopModel;
bool init() {
  FrontendConfig cfg{};
  FrontendFillConfigWithDefaults(&cfg);
  cfg.window.size_ms=30;
  cfg.window.step_size_ms=10;
  cfg.filterbank.num_channels=40;
  cfg.filterbank.lower_band_limit=125;
  cfg.filterbank.upper_band_limit=7500;
  cfg.noise_reduction.smoothing_bits=10;
  cfg.noise_reduction.even_smoothing=0.025f;
  cfg.noise_reduction.odd_smoothing=0.06f;
  cfg.noise_reduction.min_signal_remaining=0.05f;
  cfg.pcan_gain_control.enable_pcan=true;
  cfg.pcan_gain_control.strength=.95f;
  cfg.pcan_gain_control.offset=80;
  cfg.pcan_gain_control.gain_bits=21;
  cfg.log_scale.enable_log=true;
  cfg.log_scale.scale_shift=6;
  if(!FrontendPopulateState(&cfg,&front,16000))return false;

  ops.AddCallOnce(); ops.AddVarHandle(); ops.AddReshape(); ops.AddReadVariable();
  ops.AddStridedSlice(); ops.AddConcatenation(); ops.AddAssignVariable();
  ops.AddConv2D(); ops.AddDepthwiseConv2D(); ops.AddFullyConnected();
  ops.AddLogistic(); ops.AddQuantize(); ops.AddSplitV();
  return true;
}
Echo echo;
struct Frame { unsigned key,seq,end,gen; int16_t pcm[160]; };
// 10 ms per frame. A handoff can occupy both cores for more than 200 ms.
// Leave two capture frames for the TX delay plus a full echo search window.
constexpr unsigned queueFrames=36;
static_assert((queueFrames+2)*Echo::block+Echo::searchReserve<=Echo::size,
              "Extend the reference history before increasing the wake queue");
std::atomic<unsigned> config{0},overflow{0},peak{0};
unsigned seq=0;
QueueHandle_t queue=nullptr;
Callback dispatch=nullptr;
void worker(void*) {
  const bool ready=init() && echo.init();
  // TX publishes the reference only after i2s_channel_write completes.
  // Wait two mic frames for the matching samples, without blocking I2S.
  // Old epochs and any missing frame reset the FIFO before use.
  Frame frame{},delay[2]{};
  unsigned buffered=0,slot=0,received=0,inputKey=0;
  unsigned prev=0,last=0,k=0;
  int8_t features[120]{};
  int16_t block[160]{};
  unsigned fill=0;
  while (true) {
    xQueueReceive(queue,&frame,portMAX_DELAY);
    const auto key=frame.key;
    if (!key || key!=config.load()) continue;
    if (inputKey!=key || received+1!=frame.seq) buffered=slot=0;
    inputKey=key; received=frame.seq;
    if (buffered<2) { delay[buffered++]=frame; continue; }
    std::swap(frame,delay[slot]);
    slot^=1;
    if (key!=prev || last+1!=frame.seq) {
      if (!ready || !mainModel.select((key&Main)?((key>>2)&3):0) ||
          !stopModel.select((key&Stop)?4:0)) {
        dispatch(key>>4,0); continue;
      }
      FrontendReset(&front); k=0; fill=0; prev=key; echo.reset();
      echo.enabled=true;
      if (!config.load()) echo.enabled=false;
    }
    last=frame.seq;
    echo.process(frame.pcm,frame.end,frame.gen,[&](const int16_t* samples,unsigned n) {
      while(n && key==config.load()) {
        const unsigned take=std::min(n,160-fill);
        memcpy(block+fill,samples,take*sizeof(int16_t));
        fill+=take; samples+=take; n-=take;
        if(fill<160) return;
        fill=0;
        size_t used=0;
        auto f=FrontendProcessSamples(&front,block,160,&used);
        if (!f.size) continue;
        if (used!=160 || f.size!=40) { dispatch(key>>4,0); return; }
        for (int i=0;i<40;i++)
          features[k*40+i]=std::min(255,(f.values[i]*256+333)/666)-128;
        if (++k<3) continue;
        k=0;
        int a=mainModel.infer(features), b=stopModel.infer(features);
        if (a>0) score=mainModel.scores.total/5;
        if (a || b) dispatch(key>>4,(a<0 || b<0)?0:b?Stop:Main);
      }
    });
    // Yield to lower priorities only while there is ample headroom.
    if ((frame.seq&15)==0) {
      const auto pending=uxQueueMessagesWaiting(queue);
      if (pending>3 && pending<queueFrames/2) vTaskDelay(1);
    }
  }
}
}
bool start(Callback callback) {
  if (queue) return true;
  dispatch=callback;
  constexpr unsigned caps=MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT;
  queue=xQueueCreateWithCaps(queueFrames,sizeof(Frame),caps);
  if (!queue) return false;
  static TaskHandle_t task=nullptr;
  // Run above LMS read-ahead (2) but below PCM output and mic capture.
  if (xTaskCreatePinnedToCoreWithCaps(worker,"local-wake",16384,nullptr,3,&task,0,caps)==pdPASS) return true;
  vQueueDeleteWithCaps(queue); queue=nullptr; return false;
}
unsigned probability() { return score; }
void set(unsigned w,unsigned mask,unsigned epoch,unsigned level) {
  sensitivity=level;
  config.store(mask?((epoch<<4)|(w<<2)|mask):0);
  if (!mask) echo.enabled=false;
}
void feed(const int16_t* mono) {
  const auto cfg=config.load();
  if (!cfg) return;
  Frame frame{cfg,++seq,echo.head.load(),echo.discontinuity.load(),{}};
  memcpy(frame.pcm,mono,sizeof(frame.pcm));
  if (!xQueueSend(queue,&frame,0)) ++overflow;
  // One producer. This is sampled occupancy, not a count of lost frames.
  const unsigned pending=uxQueueMessagesWaiting(queue);
  if (pending>peak.load()) peak.store(pending);
}
void reference(unsigned src,unsigned hz,const int32_t* pcm,size_t n) { echo.write(src,hz,pcm,n); }
unsigned echoLag() { return echo.alignment; }
unsigned coherence() { return echo.correlation; }
unsigned cancelled() { return echo.processed; }
unsigned resyncs() { return echo.slips; }
unsigned suppression() { return echo.removed; }
unsigned drops() { return overflow.load(); }
unsigned queuePeak() { return peak.load(); }
unsigned queued() { return queue ? uxQueueMessagesWaiting(queue) : 0; }
}
