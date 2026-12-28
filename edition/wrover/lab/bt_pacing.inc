// Host-only A2DP delivery and DMA consumer for test_bt_callbacks.py.
// The real render loop runs with a millisecond clock and short I2S writes.
// Hold complete callbacks, then catch up without losing a single source frame.
namespace Pace {
constexpr unsigned descriptor=192, capacityFrames=14*descriptor, maxChunk=1152;
unsigned chunk, chunks;
unsigned rate, elapsed, sent, rendered, initial, missing, queued, fraction;
bool draining, severe;

void feed() {
  const unsigned wait=elapsed%600;
  if(severe && elapsed>=1800 && elapsed<2000) return;
  // A range of delivery gaps, each longer than the classic ESP32 DMA buffer.
  if(elapsed>=600 && wait<68+10*((elapsed/600)%5)) return;
  while(sent<chunk*chunks && uint64_t(sent)*1000<=uint64_t(elapsed)*rate) {
    uint32_t src[maxChunk];
    for(unsigned i=0;i<chunk;i++) src[i]=0x10000u+sent++;
    MnBt::receive(reinterpret_cast<const uint8_t*>(src),sizeof(uint32_t)*chunk);
  }
}
void advance(unsigned ms) {
  while(ms--) {
    ++clockTime;
    ++elapsed;
    assert(elapsed<48000);
    if(draining) {
      fraction+=rate;
      const unsigned need=fraction/1000;
      fraction%=1000;
      if(queued<need) {
        missing+=need-queued;
        missed=missing/descriptor;
        queued=0;
      } else queued-=need;
    }
    feed();
    if(rendered==chunks*chunk && elapsed>initial+1000*uint64_t(rendered)/rate+150)
      throw 2;
  }
}
void submit(const uint8_t* src,size_t n) {
  assert(n%4==0);
  while(queued+n/4>capacityFrames) advance(1);
  if(!draining){initial=elapsed;draining=true;}
  for(size_t i=0;i<n;i+=4) {
    uint32_t data;
    memcpy(&data,src+i,4);
    assert(data==0x10000u+rendered++);
    ++queued;
  }
  if(rendered==chunks*chunk) draining=false;
}
void run(unsigned hz,bool ap,unsigned framesPerCallback,bool injectLongGap=false) {
  using namespace MnBt;
  Message m{};
  automatic(true);
  m.conn_stat.state=ESP_A2D_CONNECTION_STATE_CONNECTED;
  sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
  m.audio_cfg.mcc.type=ESP_A2D_MCT_SBC;
  m.audio_cfg.mcc.cie.sbc_info.samp_freq=hz==44100?2:1;
  sink(ESP_A2D_AUDIO_CFG_EVT,&m);
  m.audio_stat.state=ESP_A2D_AUDIO_STATE_STARTED;
  sink(ESP_A2D_AUDIO_STATE_EVT,&m);
  airplay=ap;
  const auto cancels=cancellations, prior=opens;
  const unsigned before=dmaMissed, events=dmaGaps, in=pcmFrames, out=outputFrames;
  severe=injectLongGap;
  assert(framesPerCallback && framesPerCallback<=maxChunk);
  chunk=framesPerCallback;
  chunks=1920000/chunk;
  rate=hz;
  elapsed=sent=rendered=initial=missing=queued=fraction=missed=0;
  draining=false;
  active=true;
  feed();
  try {render(nullptr);}catch(int code){assert(code==2);}
  active=false;
  assert(cancellations==cancels+int(ap) && opens==prior+1);
  assert(!airplay && rendered==chunks*chunk && drops()==0);
  printf("%u Hz %s -> BT (%s, %u frames/callback): first write %u ms, %u missing simulated frames, %u queue drops, %u frames delivered\n",
         hz,ap?"AirPlay":"radio",severe?"200 ms stall":"bursts",chunk,initial,missing,drops(),rendered);
  fflush(stdout);
  assert(pcmFrames-in==sent && outputFrames-out==rendered);
  assert(initial<=maxPrimeMs);
  assert(dmaMissed-before==missed);
  if(severe) {
    assert(missing>=descriptor && dmaGaps>events && maxRxGapMs>=200);
  } else assert(!missing && dmaGaps==events);
  m.conn_stat.state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
  sink(ESP_A2D_CONNECTION_STATE_EVT,&m);
  inUse=false;
}
}
