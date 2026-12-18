#pragma once
#include <Arduino.h>
#include "MuseTrust.h"
#include "esp_ota_ops.h"
#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "nvs.h"
namespace museota {
#ifdef MUSE_OTA_FIXTURE
constexpr const char* base="http://10.89.0.1:8088/releases/";
#else
constexpr const char* base="https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/";
#endif
struct __attribute__((packed)) Release {
    uint8_t target[8];
    uint32_t version,size;
    uint8_t sha[32],sigLen,sig[72];
};
static_assert(sizeof(Release)==121);
inline bool authentic(const Release& x){
    if(memcmp(x.target,"MUSE-S3B",8) || x.version<24 || x.version>999999 ||
       x.size<=0x300000 || x.size>0x500000 || x.sigLen<8 || x.sigLen>72)return false;
    for(int i=x.sigLen;i<72;i++)if(x.sig[i])return false;
    uint8_t hash[32];
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok=mbedtls_sha256(reinterpret_cast<const uint8_t*>(&x),48,hash,0)==0 &&
        mbedtls_pk_parse_public_key(&pk,museTrust,sizeof(museTrust))==0 &&
        mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,hash,32,x.sig,x.sigLen)==0;
    mbedtls_pk_free(&pk);
    return ok;
}
inline bool get(const char* key, Release& x){
    nvs_handle_t n;
    if(nvs_open("muse-b",NVS_READONLY,&n)!=ESP_OK)return false;
    size_t s=sizeof(x);
    bool ok=nvs_get_blob(n,key,&x,&s)==ESP_OK && s==sizeof(x);
    nvs_close(n);
    return ok && authentic(x);
}
inline bool set(const char* key,const Release* x){
    nvs_handle_t n;
    if(nvs_open("muse-b",NVS_READWRITE,&n)!=ESP_OK)return false;
    auto err=x?nvs_set_blob(n,key,x,sizeof(*x)):nvs_erase_key(n,key);
    bool ok=(err==ESP_OK || (!x && err==ESP_ERR_NVS_NOT_FOUND)) && nvs_commit(n)==ESP_OK;
    nvs_close(n);
    return ok;
}
struct Sink {
    uint8_t *dst;
    size_t size,used;
    bool overflow;
    uint32_t start;
    void (*progress)(int);
};
inline esp_err_t event(esp_http_client_event_t* e){
    auto* out=static_cast<Sink*>(e->user_data);
    if(e->event_id!=HTTP_EVENT_ON_DATA || esp_http_client_get_status_code(e->client)!=200)return ESP_OK;
    if(e->data_len<0 || size_t(e->data_len)>out->size-out->used || millis()-out->start>180000){
        out->overflow=true;
        return ESP_FAIL;
    }
    memcpy(out->dst+out->used,e->data,e->data_len);
    out->used+=e->data_len;
    if(out->progress)out->progress(int(out->used*100/out->size));
    return ESP_OK;
}
inline int fetch(const char* url,void* dest,size_t len,void(*progress)(int)=nullptr){
    Sink sink{static_cast<uint8_t*>(dest),len,0,false,millis(),progress};
    esp_http_client_config_t config={};
    config.url=url;
    config.event_handler=event;
    config.user_data=&sink;
    config.timeout_ms=15000;
    config.buffer_size=4096;
    config.buffer_size_tx=2048;
    config.max_redirection_count=4;
    config.user_agent="RaspiAudio-Muse-B/1";
#ifndef MUSE_OTA_FIXTURE
    config.crt_bundle_attach=esp_crt_bundle_attach;
#endif
    esp_http_client_handle_t c=esp_http_client_init(&config);
    if(!c)return -1;
    auto result=esp_http_client_perform(c);
    int status=esp_http_client_get_status_code(c);
    esp_http_client_cleanup(c);
    if(result!=ESP_OK)return -2;
    if(status!=200)return status;
    return sink.used==len && !sink.overflow?200:-3;
}
inline bool layout(){
    const auto *a=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_OTA_0,"app0");
    const auto *r=esp_partition_find_first(ESP_PARTITION_TYPE_APP,ESP_PARTITION_SUBTYPE_APP_FACTORY,"rescue");
    return a && r && a->address==0x300000 && a->size==0x500000 && r->address==0x10000 && r->size==0x200000;
}
}
