#include <Arduino.h>
#include <WiFi.h>
#include "MuseOta.h"
SET_LOOP_TASK_STACK_SIZE(20480);
// Emulator-only transport smoke test. Never touches the boot selector or an app.
void setup(){
  Serial.begin(115200);
  WiFi.persistent(false);
  WiFi.mode(WIFI_STA);
  WiFi.begin("myssid","mypassword");
  while(WiFi.status()!=WL_CONNECTED)delay(100);
  Serial.println("PROBE connected");
  museota::Release x;
  String u=String(museota::base)+"latest/download/muse-b.v1";
  Serial.printf("PROBE manifest %d\n",museota::fetch(u.c_str(),&x,sizeof(x)));
  u=String(museota::base)+"download/v2.0-squeezelite-beta22/application-fcd6f280eafb9f99.bin";
  constexpr size_t length=4150432;
  auto* buf=(uint8_t*)heap_caps_malloc(length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
  if(!buf){Serial.println("PROBE OOM");return;}
  int code=museota::fetch(u.c_str(),buf,length);
  Serial.printf("PROBE asset %d ",code);
  if(code==200) {
    uint8_t hash[32];
    mbedtls_sha256(buf,length,hash,0);
    for(auto byte:hash)Serial.printf("%02x",byte);
  }
  free(buf);
  Serial.println("\nPROBE done");
}
void loop(){delay(1000);}
