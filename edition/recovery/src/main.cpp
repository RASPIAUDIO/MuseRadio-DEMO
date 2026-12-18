#ifdef MUSE_OTA_PROBE
#include "../lab/probe.h"
#else
#include <Arduino.h>
#include <atomic>
#include <WiFi.h>
#include <TFT_eSPI.h>
#include "esp_ota_ops.h"
#include "esp_http_server.h"
#include "esp_random.h"
#include "mbedtls/sha256.h"
#include <LittleFS.h>
#include <WiFiMulti.h>
#include "cJSON.h"
#ifdef RECOVERY_SIM_STA
#define MUSE_OTA_FIXTURE
#include "fixture_digest.h"
#else
#include "player_digest.h"
#endif
#include "MuseOta.h"
SET_LOOP_TASK_STACK_SIZE(20480);
using museota::Release;
static size_t expectedSize=baseSize;
static const uint8_t* expectedSha=baseSha;
static Release installed{}, pending{};

static TFT_eSPI panel;
static const esp_partition_t *player;
static std::atomic<bool> busy{false},valid{false};
static std::atomic<uint32_t> restartAt{0};
static char ssid[32], password[16];

static void message(const char* line, uint16_t color=TFT_WHITE) {
  panel.fillRect(0,164,320,76,TFT_BLACK);
  panel.setTextColor(color,TFT_BLACK);
  panel.drawString(line,12,168,2);
  panel.setTextColor(TFT_LIGHTGREY,TFT_BLACK);
  panel.drawString("Keep USB power connected",12,211,2);
  Serial.printf("RESCUE %s\n",line);
}

static bool checkFlash() {
  uint8_t block[4096], sum[32];
  mbedtls_sha256_context sha;
  mbedtls_sha256_init(&sha);
  int err=mbedtls_sha256_starts(&sha,0);
  for(size_t pos=0;!err && pos<expectedSize;pos+=sizeof(block)){
    size_t n=std::min(sizeof(block),expectedSize-pos);
    err=esp_partition_read(player,pos,block,n);
    if(!err)err=mbedtls_sha256_update(&sha,block,n);
    if((pos&0x1ffff)==0)delay(1);
  }
  if(!err)err=mbedtls_sha256_finish(&sha,sum);
  mbedtls_sha256_free(&sha);
  return !err && !memcmp(sum,expectedSha,sizeof(sum));
}

static bool choosePlayer() {
  if(!valid || esp_ota_set_boot_partition(player)!=ESP_OK) return false;
  message("Verified. Starting Muse Radio",TFT_GREEN);
  restartAt=millis()+1800;
  return true;
}

static const char pageHtml[]=R"html(<!doctype html><meta charset=utf-8>
<meta name=viewport content="width=device-width,initial-scale=1">
<title>Muse Radio Recovery</title><style>
body{background:#0d1521;color:#eef6ff;font:17px/1.5 system-ui;margin:9vh auto;max-width:31rem;padding:1rem}
b{color:#69d7ff}button,input{font:inherit;margin:1rem 0;max-width:100%}button{border:none;background:#56cfff;color:#102334;padding:.7rem 1rem;border-radius:.6rem}button:disabled{opacity:.5}
progress,output{width:100%;display:block}
</style><b>MUSE RADIO &nbsp; / &nbsp; S3</b><h1>Recovery</h1>
<p>Choose the saved Muse Radio player file for this Recovery. The radio checks it before writing. Stations and Wi-Fi settings stay on the radio.</p>
<input id=f type=file accept=".bin"><br><button id=install disabled>Install player</button>
<progress id=m value=0 max=1></progress><output id=o>Keep USB power connected.</output>
<button id=back hidden>Return to radio</button>
<script>
const get=id=>document.getElementById(id);
const f=get('f'),go=get('install'),back=get('back'),o=get('o'),bar=get('m');
fetch('/status').then(r=>r.json()).then(s=>back.hidden=!s.valid);
f.onchange=()=>go.disabled=!f.files.length;
function send(path,file){
 if(file&&!confirm('Install the verified player now?'))return;
 go.disabled=back.disabled=f.disabled=true;
 const x=new XMLHttpRequest();x.open('POST',path);x.setRequestHeader('X-Muse-Recovery','1');
 x.upload.onprogress=e=>{if(e.lengthComputable)bar.value=e.loaded/e.total};
 x.upload.onload=()=>o.textContent='Checking and writing. Keep power connected.';
 x.onload=()=>{o.textContent=x.responseText;if(x.status!==200)go.disabled=back.disabled=f.disabled=false};
 x.onerror=()=>o.textContent='Connection lost. Reconnect and check the radio.';
 o.textContent='Uploading…';x.send(file);
}
go.onclick=()=>send('/install',f.files[0]);back.onclick=()=>send('/return',null);
</script>)html";

static esp_err_t readPage(httpd_req_t* req) {
  httpd_resp_set_hdr(req,"Cache-Control","no-store");
  if(!strcmp(req->uri,"/status")){
    httpd_resp_set_type(req,"application/json");
    return httpd_resp_sendstr(req,valid?"{\"valid\":true}":"{\"valid\":false}");
  }
  return httpd_resp_sendstr(req,pageHtml);
}

static bool allowed(httpd_req_t* req) {
  char marker[8];
  return !restartAt &&
    httpd_req_get_hdr_value_str(req,"X-Muse-Recovery",marker,sizeof(marker))==ESP_OK &&
    !strcmp(marker,"1") && !busy.exchange(true);
}
static esp_err_t writeImage(const uint8_t* buf) {
  valid=false;
  message("Writing verified player");
  esp_ota_handle_t ota;
  esp_err_t result=esp_ota_begin(player,OTA_WITH_SEQUENTIAL_WRITES,&ota);
  if(result==ESP_OK){
    for(size_t pos=0;pos<expectedSize;pos+=16384){
      result=esp_ota_write(ota,buf+pos,std::min(expectedSize-pos,size_t(16384)));
      if(result!=ESP_OK)break;
      if(!(pos&0x1ffff)){
        panel.fillRect(12,191,pos*296/expectedSize,6,TFT_CYAN);
        Serial.printf("RESCUE wrote %u\n",unsigned(pos));
      }
      delay(1);
    }
    if(result==ESP_OK)result=esp_ota_end(ota);
    else esp_ota_abort(ota);
  }

  if(result==ESP_OK)valid=checkFlash();
  return valid ? ESP_OK : ESP_FAIL;
}

static bool joinStation(){
  // Only read the saved network list. Never format LittleFS on a failed mount.
  if(!LittleFS.begin(false))return false;
  fs::File f=LittleFS.open("/wifi.json","r");
  String data;
  if(f && f.size()<=8192)data=f.readString();
  f.close();
  LittleFS.end();
  WiFiMulti networks;
  auto* json=cJSON_Parse(data.c_str());
  auto* list=cJSON_GetObjectItemCaseSensitive(json,"networks");
  cJSON* row=nullptr;
  int count=0;
  cJSON_ArrayForEach(row,list){
    auto* a=cJSON_GetObjectItemCaseSensitive(row,"ssid");
    auto* b=cJSON_GetObjectItemCaseSensitive(row,"pwd");
    if(cJSON_IsString(a) && cJSON_IsString(b) && networks.addAP(a->valuestring,b->valuestring))count++;
  }
  cJSON_Delete(json);
  if(count)for(int n=0;n<3;n++)if(networks.run(7500)==WL_CONNECTED)return true;
  return false;
}
static void showProgress(int percent){
  static int last=-1;
  if(percent==last)return;
  last=percent;
  panel.fillRect(12,108,296*percent/100,9,TFT_CYAN);
}
static bool finishPending(){
  if(!museota::set("installed",&pending))return false;
  if(!museota::set("request",nullptr))return false;
  return choosePlayer();
}
static bool installPending(){
  panel.setTextColor(TFT_WHITE,TFT_BLACK);
  panel.drawString(String("Updating to B")+pending.version,12,56,4);
  message("Connecting to Wi-Fi");
  WiFi.mode(WIFI_STA);
  if(!joinStation())return false;
  String url=String(museota::base)+"download/muse-b-"+pending.version+"/muse-radio-b.bin";
  message("Downloading from GitHub");
  uint8_t* buf=(uint8_t*)heap_caps_malloc(pending.size,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!buf)return false;
  int status=museota::fetch(url.c_str(),buf,pending.size,showProgress);
  uint8_t sum[32];
  bool accepted=status==200 && mbedtls_sha256(buf,pending.size,sum,0)==0 &&
     memcmp(sum,pending.sha,32)==0 && buf[0]==0xe9 && buf[12]==9 && buf[13]==0;
  Serial.printf("RESCUE download HTTP %d verified %d\n",status,int(accepted));
  if(!accepted){free(buf);return false;}
  expectedSize=pending.size;
  expectedSha=pending.sha;
  bool written=writeImage(buf)==ESP_OK;
  free(buf);
  if(written)return finishPending();
  return false;
}
static bool recoverUpdate(){
  bool known=museota::get("installed",installed) && installed.version>baseVersion;
  if(known){expectedSize=installed.size;expectedSha=installed.sha;}
  valid=checkFlash();
  if(!museota::get("request",pending))return false;
  if(pending.version<=(known?installed.version:baseVersion)){
    museota::set("request",nullptr);
    return valid && pending.version==installed.version && choosePlayer();
  }
  // An interruption after the last block must not trigger another erase.
  if(!valid){
    expectedSize=pending.size;expectedSha=pending.sha;
    valid=checkFlash();
    if(valid)return finishPending();
  }
  if(installPending())return true;
  message("Update failed. Checking player",TFT_ORANGE);
  delay(1600);
  if(valid && expectedSha!=pending.sha && museota::set("request",nullptr))return choosePlayer();
  // Keep the ticket for a cold retry. Offer a wired-down, pinned fallback
  // via the private AP if GitHub or the saved Wi-Fi is not reachable.
  if(expectedSha==pending.sha){
    expectedSize=known?installed.size:baseSize;
    expectedSha=known?installed.sha:baseSha;
    valid=checkFlash();
  }
  WiFi.disconnect(true,false);
  panel.fillRect(0,40,320,200,TFT_BLACK);
  return false;
}

static esp_err_t change(httpd_req_t* req) {
  if(!allowed(req)) return httpd_resp_send_err(req,HTTPD_403_FORBIDDEN,"Open the Recovery page.");
  if(!strcmp(req->uri,"/return")){
    if(!choosePlayer()) { busy=false; return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"No verified player."); }
    return httpd_resp_sendstr(req,"Returning to the radio.");
  }
  if(req->content_len!=expectedSize){
    busy=false;
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"Wrong file size. Nothing written.");
  }
  uint8_t* buf=(uint8_t*)heap_caps_malloc(expectedSize,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!buf){
    busy=false;
    return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Insufficient PSRAM.");
  }
  message("Receiving player in memory");
  uint32_t start=millis();
  size_t pos=0;
  while(pos<expectedSize && millis()-start<180000){
    int n=httpd_req_recv(req,(char*)buf+pos,std::min(expectedSize-pos,size_t(8192)));
    if(n<=0) break;
    pos+=n;
  }
  uint8_t digest[32];
  if(pos!=expectedSize || mbedtls_sha256(buf,pos,digest,0)!=0 ||
      memcmp(digest,expectedSha,sizeof(digest))){
    free(buf);
    message("Upload rejected. Try again.",TFT_ORANGE);
    busy=false;
    return httpd_resp_send_err(req,HTTPD_400_BAD_REQUEST,"File incomplete or not approved. Nothing written.");
  }
  esp_err_t result=writeImage(buf);
  free(buf);
  if(valid)museota::set("request",nullptr);
  if(!choosePlayer()){
    Serial.printf("RESCUE error %d\n",result);
    message("Write failed. Retry upload.",TFT_ORANGE);
    busy=false;
    return httpd_resp_send_err(req,HTTPD_500_INTERNAL_SERVER_ERROR,"Recovery active. Retry installation.");
  }
  return httpd_resp_sendstr(req,"Player verified. The radio will restart.");
}

static void route(httpd_handle_t h,const char *url,httpd_method_t method,esp_err_t (*fn)(httpd_req_t*)){
  httpd_uri_t u={};
  u.uri=url;
  u.method=method;
  u.handler=fn;
  ESP_ERROR_CHECK(httpd_register_uri_handler(h,&u));
}
void setup() {
  Serial.begin(115200);
  pinMode(46,OUTPUT);digitalWrite(46,LOW);
  pinMode(48,INPUT_PULLUP);
  pinMode(41,OUTPUT);
  panel.init();panel.setRotation(1);panel.fillScreen(TFT_BLACK);
  pinMode(41,OUTPUT);digitalWrite(41,HIGH);
  panel.fillRect(0,0,320,40,0x0295);
  panel.setTextColor(TFT_WHITE,0x0295);
  panel.drawString("Muse Radio   /   Recovery",12,8,4);
  const auto* running=esp_ota_get_running_partition();
  player=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"app0");
  if(!running || running->address!=0x10000 || running->size!=0x200000 ||
     running->subtype!=ESP_PARTITION_SUBTYPE_APP_FACTORY ||
     !player || player->address!=0x300000 || player->size!=0x500000 ||
     expectedSize>player->size){
    message("Wrong layout. Use USB.",TFT_RED);return;
  }
  WiFi.persistent(false);
  if(recoverUpdate())return;
  panel.setTextColor(TFT_WHITE,TFT_BLACK);
#ifdef RECOVERY_SIM_STA
  Serial.println("SIMULATION ONLY");
  WiFi.mode(WIFI_STA);
  WiFi.begin("myssid","mypassword");
  while(WiFi.status()!=WL_CONNECTED)delay(100);
#else
  // Isolated access point, per-boot password, no logging of credentials.
  WiFi.mode(WIFI_AP);
  snprintf(ssid,sizeof(ssid),"Muse-Rescue-%04X",unsigned(ESP.getEfuseMac()>>32)&65535);
  const char alphabet[]="ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
  for(int i=0;i<12;i++)password[i]=alphabet[esp_random()&31];
  if(!WiFi.softAP(ssid,password,1,0,1)){
    message("Wi-Fi failed. Use USB.",TFT_RED);return;
  }
  panel.drawString(ssid,12,48,4);
  panel.drawString(String("Password  ")+password,12,81,2);
  panel.drawString("http://192.168.4.1",12,107,4);
#endif
  httpd_config_t config=HTTPD_DEFAULT_CONFIG();
  config.stack_size=12288;
  config.lru_purge_enable=true;
  config.recv_wait_timeout=10;
  httpd_handle_t h=nullptr;
  ESP_ERROR_CHECK(httpd_start(&h,&config));
  route(h,"/",HTTP_GET,readPage);
  route(h,"/status",HTTP_GET,readPage);
  route(h,"/install",HTTP_POST,change);
  route(h,"/return",HTTP_POST,change);
  message(valid?"Press VOL to return to radio":"Ready for a verified player");
}
void loop(){
  if(restartAt && (int32_t)(millis()-restartAt)>=0)ESP.restart();
  static bool released=false;
  if(digitalRead(48))released=true;
  if(valid && released && !digitalRead(48) && !restartAt && !busy.exchange(true)){
    released=false;
    if(!choosePlayer())busy=false;
  }
  delay(40);
}

#endif
