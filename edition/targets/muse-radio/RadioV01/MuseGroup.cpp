#if ENABLE_MUSE_LMS
#include "MuseGroup.h"
#ifdef MNCAST_BT
#include "MnBtProfile.h"
#endif
#include "MuseGroupLink.h"
#include <sendspin/server/server.h>
#include <atomic>
#include <mutex>
#include <cstring>
#include <esp_heap_caps.h>
#include <esp_timer.h>
#include <nvs.h>
#include <cJSON.h>
#include "AudioModeController.h"
#include <WiFi.h>

// An outbound-only server. The single destination is a paired player or
// the nearby player selected on the sending radio.
// Nothing from the microphone, Assist, alarms or another Sendspin server is tapped.
namespace MuseGroup {
namespace {
namespace ss = sendspin::server;
constexpr size_t capacity = 86400; // 1.8 s at 48 kHz, stereo S16 in PSRAM
std::mutex gate;
std::atomic<bool> running{}, quit{}, feeding{};
std::atomic<MuseNearby::Route> channels{};
std::atomic<const char*> state{"Off"};
std::atomic<uint32_t> rateSeen{}, lastBlock{}, framesSent{}, delayMs{}, slips{}, failures{};
std::atomic<int> error{-1};
std::atomic<unsigned> retries{};
// One outstanding first-use pairing at a time. Never include the digits in
// status, persistent settings, discovery packets or logs.
constexpr int noCode=-1, awaitingCode=-2;
std::atomic<int> pendingCode{noCode};
std::atomic<int> phaseUs{};
// Read the producer's timestamp *before* consulting the clock. If another
// core publishes between the reads, we only overestimate by that interval.
// Subtract as uint32_t to handle millis() rollover.
uint32_t audioAge() {
  const uint32_t tick = lastBlock.load();
  return uint32_t(millis()) - tick;
}
std::atomic<uint32_t> lateBlocks{},peakWriteUs{};
std::atomic<uint8_t> sourceSeen{255};

class Store final : public ss::PersistenceProvider {
 public:
  nvs_handle_t handle{};
  ~Store() { if (handle) nvs_close(handle); }
  std::optional<std::vector<uint8_t>> load_blob(const std::string& k) override {
    size_t n = 0;
    if (nvs_get_blob(handle,k.c_str(),nullptr,&n)!=ESP_OK || n>512) return {};
    std::vector<uint8_t> blob(n);
    if (nvs_get_blob(handle,k.c_str(),blob.data(),&n)!=ESP_OK) return {};
    return blob;
  }
  bool save_blob(const std::string& k,const uint8_t* data,size_t n) override {
    esp_err_t rc = data && n ? nvs_set_blob(handle,k.c_str(),data,n) : nvs_erase_key(handle,k.c_str());
    return (rc==ESP_OK || (!n && rc==ESP_ERR_NVS_NOT_FOUND)) && nvs_commit(handle)==ESP_OK;
  }
};

struct Watch final : ss::ServerListener {
  explicit Watch(bool nearby): opening(nearby), retryBeforeCode(nearby) {}
  // Only retry the initial dial. An active session, refusal, wrong code or
  // explicit cancel must never trigger another pairing prompt.
  std::atomic<bool> opening;
  std::atomic<bool> retryBeforeCode, redialPairing{};
  std::atomic<const char*> reason{};
  void on_client_connected(const ss::ClientInfo&) override { opening=false; }
  void on_error(const ss::ServerError& e) override {
    using E=ss::ErrorKind;
    if (quit || error>=0) return;
    if (opening && retries<2 && (e.kind==E::DIAL_FAILED || e.kind==E::HANDSHAKE_FAILED)) {
      ++retries;
      return; // ConnectOptions schedules the next dial with Sendspin's backoff.
    }
    switch(e.kind) {
      case E::DIAL_FAILED: reason="Cannot reach player"; break;
      case E::HANDSHAKE_FAILED: reason="Player handshake failed"; break;
      case E::GOODBYE_BEFORE_ACTIVATION:
        reason=e.goodbye_reason==ss::GoodbyeReason::CONCURRENT_ATTEMPT ||
               e.goodbye_reason==ss::GoodbyeReason::ANOTHER_SERVER ?
               "Player busy" : "Player refused";
        break;
      case E::NO_PLAYABLE_FORMAT: reason="Unsupported format"; break;
      case E::PERSISTENCE_FAILED: reason="Cannot save pairing"; break;
      case E::PIPELINE_FAILED: reason="Audio setup failed"; break;
      default: reason="Sendspin unavailable"; break;
    }
    error=int(e.kind);
  }
  void on_pairing_code_needed(const ss::ClientInfo&,ss::PairMethod method,ss::CodeFormat fmt) override {
    if (method==ss::PairMethod::DYNAMIC_PAIRING_CODE && fmt==ss::CodeFormat::DIGITS) {
      retryBeforeCode=false;
      pendingCode=awaitingCode;
    }
  }
  void on_pairing_result(const ss::ClientInfo&,ss::PairingResult r) override {
    pendingCode=noCode;
    using P=ss::PairingResult;
    if (quit || error>=0 || r==P::PAIRED) return;
    if (r==P::CONNECTION_LOST && retryBeforeCode.exchange(false)) {
      redialPairing=true;
      return;
    }
    switch(r) {
      case P::CODE_MISMATCH: reason="Incorrect code"; break;
      case P::TOKEN_MISMATCH: reason="Check pairing token"; break;
      case P::CLIENT_TIMED_OUT: case P::TIMED_OUT: reason="Pairing expired"; break;
      case P::CONCURRENT_ATTEMPT: reason="Player busy"; break;
      case P::PERSISTENCE_FAILED: reason="Cannot save pairing"; break;
      case P::CONNECTION_LOST: reason="Player disconnected"; break;
      case P::CLIENT_CANCELLED: case P::CANCELLED: reason="Pairing cancelled"; break;
      default: reason="Pairing failed"; break;
    }
    error=100+int(r); quit=true;
  }
};
struct Session {
  std::string url, token, playerId, groupName;
  uint32_t ticket{}, address{};
  std::shared_ptr<ss::GroupInput> input;
  ss::SendspinServer* server{};
  int16_t* samples{};
  uint32_t rate{};
  uint8_t source{};
  uint64_t head{}, published{};
  int64_t cursor{};
  int32_t phase{}; // Q8 frames
  uint32_t delay{};
  ~Session(){ free(samples); }

  // Local output is a fixed-delay FIFO. Track the server clock by steering
  // only the outgoing copy by at most one frame per block. This prevents
  // a slightly fast I2S clock from filling the server queue over time.
  void write(int32_t* pcm,size_t n,size_t queued) {
    if (!n || n>=capacity/2) return;
    const size_t start=head%capacity;
    const auto routing=channels.load();
    MuseNearby::pack(samples,capacity,start,pcm,n,routing,true);
    const size_t first=std::min(n,capacity-start);
    const int limit=int(rate*256/1000); // 1 ms dead band
    const int trim=phase>limit ? -1 : (phase<-limit ? 1 : 0);
    // Slip at the smallest adjacent step across both channels. The ring
    // stays unmodified. At the wrap boundary defer to the next block.
    size_t before=first,after=0,from=0;
    if (trim && n==first && n>3) {
      int best=INT32_MAX;
      for(size_t i=1;i+1<n;++i) {
        const auto* p=samples+2*(start+i);
        const int change=std::abs(p[0]-p[-2])+std::abs(p[1]-p[-1]);
        if (change<best) { best=change;before=i; }
      }
      from=before-trim;
      after=n-from;
    } else {
      from=first;
      after=n-first;
    }
    const auto began=esp_timer_get_time();
    const auto w=input->write(samples+start*2,before);
    if (!head && !w.frames && w.state==ss::InputState::FULL) return;
    auto ok=[](const ss::WriteResult& w,size_t expected) {
      if (w.frames==expected) return true;
      error=400+int(w.state);
      ++failures; quit=true; return false;
    };
    if (!ok(w,before) || (after && !ok(input->write(samples+2*((start+from)%capacity),after),after))) return;
    if(routing!=MuseNearby::Route::Both)
      MuseNearby::pack(samples,capacity,start,pcm,n,routing,false);
    const int64_t playAt=input->time_of(published);
    const int64_t ahead=playAt-server->now_us();
    const auto elapsed=uint32_t(esp_timer_get_time()-began);
    if (elapsed>peakWriteUs.load()) peakWriteUs=elapsed;
    if (elapsed*uint64_t(rate)>n*1000000ULL) ++lateBlocks;
    const int64_t target=ahead*rate/1000000-int64_t(queued);
    if (target<=0 || target+int64_t(n)>=capacity) {
      error=target<=0?410:411; ++failures; quit=true; return;
    }
    phaseUs=head ? int((target-int64_t(delay))*1000000/rate) : 0;
    if (!head || std::abs(target-int64_t(delay))>int64_t(rate/20)) {
      if(head) ++slips;
      delay=uint32_t(target);
      cursor=int64_t(head)-target;
      delayMs=delay*1000/rate;
      phase=0;
    } else {
      phase+=(int32_t(target-delay)*256-phase)/16;
    }
    for (size_t i=0;i<n;++i,++cursor) {
      if (cursor<0) { pcm[2*i]=pcm[2*i+1]=0; continue; }
      const size_t p=(cursor%capacity)*2;
      pcm[2*i]=int32_t(samples[p])*65536;
      pcm[2*i+1]=int32_t(samples[p+1])*65536;
    }
    head+=n;
    published+=before+after;
    framesSent=uint32_t(published);
  }

  void run() {
    Store store;
    if (nvs_open("muse_leader",NVS_READWRITE,&store.handle)!=ESP_OK) { state="Storage unavailable"; return; }
    samples=(int16_t*)heap_caps_malloc(capacity*4,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if (!samples) { state="No delay memory"; return; }
    const bool nearby=!playerId.empty();
    Watch watch(nearby);
    ss::SendspinServer engine;
    server=&engine;
    ss::ServerConfig cfg;
    cfg.name=groupName;
    cfg.advertise=cfg.browse=false;
    cfg.listen_port=0;
    // Exactly one outbound URL, no listener or browser. Temporary playback
    // approval avoids an idle MA connection winning the first activation.
    cfg.approve_all_clients=ticket!=0;
    auto rc=engine.start(cfg,&store,&watch);
    if (rc!=ss::StartResult::OK) { error=200+int(rc); state="Server start failed"; return; }
    if(ticket) {
      state="Contacting Muse";
      if(!MuseGroupLink::invitePlayer(address,ticket,
                                     playerId.c_str(),engine.server_id().c_str()) || quit) {
        state=quit?"Off":"Speaker unavailable"; engine.stop(); return;
      }
    }
    ss::ConnectOptions dial;
    dial.retry_until_connected=nearby;
    if (!engine.connect_url(url,dial)) { state="Cannot dial"; engine.stop(); return; }
    state="Connecting";
    const uint32_t began=millis();
    bool pairing=false, approved=false, connected=false;
    uint32_t firstPaired=0;
    while (!quit) {
      vTaskDelay(pdMS_TO_TICKS(100));
      if (WiFi.status()!=WL_CONNECTED) { state="Wi-Fi disconnected"; break; }
      if (!input && millis()-began>(ticket?20000U:nearby?100000U:30000U)) { state="Connection timeout"; break; }
      if (error>=0) break;
      if (watch.redialPairing.exchange(false)) {
        pairing=false;
        state="Retrying pairing";
      }
      auto clients=engine.clients();
      if (clients.empty()) {
        if (connected) { state="Player disconnected"; break; }
        if (watch.opening && retries) state=retries==1?"Retrying 2/3":"Retrying 3/3";
        continue;
      }
      const auto& c=clients.front();
      if (clients.size()!=1 || c.accepted || c.credential_mismatch) { state="Check pairing"; break; }
      if (nearby && c.client_id!=playerId) { state="Different player"; break; }
      // Another idle server can win arbitration before our first pairing
      // request. Once the discovered ID matches a known player, begin_pairing
      // can dial it directly with pairing in the very first activation.
      if (!c.connected) {
        if (connected) { state="Player disconnected"; break; }
        if (ticket || !nearby || c.paired || c.pairing || pairing) continue;
        watch.retryBeforeCode=false;
        if (!engine.begin_pairing(c.client_id,ss::PairingOptions{})) continue;
        pairing=true; state="Pairing";
        continue;
      }
      if (ticket && !c.paired && !c.unpaired_access) { state="Check Auto discovery"; break; }
      if (!ticket && !c.paired) {
        if (nearby) {
          if (!pairing && !c.pairing) {
            if(!engine.begin_pairing(c.client_id,ss::PairingOptions{})) { state="Check player version"; break; }
            pairing=true; state="Pairing";
          }
          int digits=pendingCode.load();
          if(digits>=0 && pendingCode.compare_exchange_strong(digits,noCode)) {
            char pin[7]; snprintf(pin,sizeof pin,"%06u",unsigned(digits)%1000000);
            if(!engine.submit_pairing_code(c.client_id,pin)) { state="Pairing expired"; break; }
          }
          continue;
        }
        if (pairing || c.pairing) continue;
        if (token.empty() || !engine.submit_pairing_token(c.client_id,token)) { state="Check pairing token"; break; }
        state="Pairing"; pairing=true;
        continue;
      }
      connected=true;
      if (!firstPaired) firstPaired=millis();
      if (nearby && !input && millis()-firstPaired>10000) { state="Start radio or USB"; break; }
      if (!c.approval) {
        if (!approved) approved=engine.approve(c.client_id,ss::ApprovalScope::PLAYBACK);
        continue;
      }
      if (input) {
        if (sourceSeen!=source) { state="Source changed"; break; }
        if (rateSeen!=rate) { state="Rate changed"; break; }
        if (audioAge()>1500) { state="Audio timeout"; break; }
        if (framesSent) state="Sharing";
        continue;
      }
      state="Waiting for audio";
      rate=rateSeen; source=sourceSeen;
      if ((rate!=44100 && rate!=48000) || audioAge()>500) continue;
      auto group=engine.default_group();
      if (!group || !engine.set_player_format(c.client_id,ss::StreamFormat{ss::StreamCodec::PCM,rate,2,16})) {
        state="Unsupported format"; break;
      }
      ss::InputOptions options;
      options.format={rate,2,ss::SampleFormat::S16};
      options.kind=ss::InputKind::BUFFERED;
      auto opened=engine.open_input(*group,options);
      if (!opened.input) { error=300+int(opened.result); state="Input unavailable"; break; }
      input=std::move(opened.input);
      feeding=true;
      state="Buffering";
    }
    feeding=false;
    { std::lock_guard<std::mutex> lock(gate); if (input) input->stop(); input.reset(); }
    engine.stop();
    if (failures) state=error==401?"Server queue full":"Timing or buffer error";
    else if (watch.reason.load()) state=watch.reason.load();
    else if (quit) state="Off";
  }
};
Session* active{};
void task(void* ptr) {
  auto s=static_cast<Session*>(ptr);
  s->run();
  { std::lock_guard<std::mutex> lock(gate); active=nullptr; }
  delete s;
  pendingCode=noCode;
  running=false;
  vTaskDelete(nullptr);
}
} // namespace

// Only the leader needs the CPU budget. Pairing never touches wake settings.
// All stop and failure paths clear feeding before tearing down the server.
bool wakePaused() { return feeding.load(); }
static bool launch(const char* ip,const char* token,const char* playerId,const char* groupName,uint32_t ticket=0) {
#ifdef MN_BT_GUEST
  // Guest discovery and playback run independently in MuseMultiroom.
  return false;
#endif
  IPAddress dest;
  const auto local=WiFi.localIP(), mask=WiFi.subnetMask();
  if (WiFi.status()!=WL_CONNECTED || !dest.fromString(ip) || !uint32_t(mask) ||
      (uint32_t(dest)&uint32_t(mask))!=(uint32_t(local)&uint32_t(mask)) || dest==local || dest[0]>=224 ||
      dest[0]==127 || !dest[0] || !(uint32_t(dest)&~uint32_t(mask)) ||
      !(~uint32_t(dest)&~uint32_t(mask)) || strlen(token)>180) return false;
  std::lock_guard<std::mutex> lock(gate);
  if (running || MuseGroupLink::watching() || heap_caps_get_free_size(MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT)<60*1024 ||
#ifdef MUSE_WROVER
      // One local delay + two seconds of staging + 2.5 s of payloads at
      // 48 kHz stereo S16 take 1,213,440 bytes before transport overhead.
      heap_caps_get_largest_free_block(MALLOC_CAP_SPIRAM)<480*1024 ||
      heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<1472*1024) return false;
#else
      heap_caps_get_free_size(MALLOC_CAP_SPIRAM)<1750*1024) return false;
#endif
  auto s=new Session;
  s->url="ws://"+std::string(dest.toString().c_str())+":8928/sendspin";
  s->token=token;
  s->playerId=playerId;
  s->groupName=groupName;
  s->ticket=ticket;
  s->address=uint32_t(dest);
  quit=false; rateSeen=0; sourceSeen=255; failures=0; slips=0; framesSent=0; delayMs=0; error=-1; retries=0;
  phaseUs=0; lateBlocks=0; peakWriteUs=0;
  active=s; running=true; state="Starting";
  if (xTaskCreate(task,"muse-leader",8192,s,3,nullptr)!=pdPASS) {
    running=false; active=nullptr; delete s; state="No task memory"; return false;
  }
  return true;
}
bool start(const char* ip,const char* token) { return launch(ip,token,"","Muse Radio"); }
bool startNearby(const char* ip,const char* playerId,const char* name,uint32_t ticket) {
  return MuseNearby::validId(playerId) && launch(ip,"",playerId,name,ticket);
}
void setRoute(MuseNearby::Route r) { channels=r; }
MuseNearby::Route route() { return channels.load(); }
bool needsCode() { return pendingCode==awaitingCode; }
bool enterCode(const char* pin) {
  if(strlen(pin)!=6 || strspn(pin,"0123456789")!=6) return false;
  int old=awaitingCode;
  return pendingCode.compare_exchange_strong(old,atoi(pin));
}
bool isRunning() { return running; }
const char* description() { return state.load(); }
void stop() { quit=true; }
void process(uint8_t source,uint32_t rate,int32_t* pcm,size_t frames,size_t dma) {
  if (!running || quit) return;
  if (source!=uint8_t(AudioMode::Radio) && source!=uint8_t(AudioMode::UsbAudio)) {
    if (feeding) quit=true;
    return;
  }
  rateSeen=rate; sourceSeen=source; lastBlock=millis();
  if (!feeding) return;
  std::unique_lock<std::mutex> lock(gate,std::try_to_lock);
  if (lock && feeding && active && active->source==source && active->rate==rate)
    active->write(pcm,frames,dma);
}
void status(cJSON* root) {
  auto g=cJSON_AddObjectToObject(root,"group");
  cJSON_AddStringToObject(g,"state",state.load());
  cJSON_AddBoolToObject(g,"active",running);
  cJSON_AddBoolToObject(g,"listening",MuseGroupLink::listening());
  cJSON_AddBoolToObject(g,"auto_discovery",MuseGroupLink::discoverable());
  cJSON_AddStringToObject(g,"channels",MuseNearby::label(route()));
  cJSON_AddNumberToObject(g,"error",error);
  cJSON_AddNumberToObject(g,"retries",retries);
  cJSON_AddBoolToObject(g,"wake_paused",wakePaused());
  cJSON_AddNumberToObject(g,"rate",rateSeen);
  cJSON_AddNumberToObject(g,"frames",framesSent);
  cJSON_AddNumberToObject(g,"delay_ms",delayMs);
  cJSON_AddNumberToObject(g,"realignments",slips);
  cJSON_AddNumberToObject(g,"failures",failures);
  cJSON_AddNumberToObject(g,"queue_phase_us",phaseUs);
  cJSON_AddNumberToObject(g,"slow_writes",lateBlocks);
  cJSON_AddNumberToObject(g,"max_write_us",peakWriteUs);
}
}
#endif
