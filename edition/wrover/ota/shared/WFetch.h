#pragma once
#include "WTrust.h"
#include <stdlib.h>
#include <stdbool.h>
#include "esp_http_client.h"
#include "esp_crt_bundle.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_sntp.h"
#include <string.h>
#include <strings.h>
#include <time.h>
#include <sys/time.h>

#ifdef W_HTTPS_FIXTURE
#define W_ORIGIN "https://10.89.0.1:8443"
#else
#define W_ORIGIN "https://github.com"
#endif
#define W_BASE W_ORIGIN "/RASPIAUDIO/MuseRadio-DEMO/releases/download/"
#define W_ASSET_PATH "/assets/"
static inline void w_start_clock(void) {
#ifdef W_HTTPS_FIXTURE
    // The isolated namespace has no public NTP. TLS still checks validity dates.
    struct timeval t = { .tv_sec=1798200000, .tv_usec=0 };
    settimeofday(&t,NULL);
#else
    if (time(NULL) < 1735689600 && !esp_sntp_enabled()) {
        esp_sntp_setoperatingmode(SNTP_OPMODE_POLL);
        esp_sntp_setservername(0,"time.cloudflare.com");
#if CONFIG_LWIP_SNTP_MAX_SERVERS > 1
        esp_sntp_setservername(1,"pool.ntp.org");
#endif
        esp_sntp_init();
    }
#endif
}
static inline bool w_clock(void) {
    w_start_clock();
    for(int i=0;i<150 && time(NULL)<1735689600;++i) vTaskDelay(pdMS_TO_TICKS(100));
    return time(NULL)>=1735689600;
}

static inline bool w_redirect(const char *url) {
    if(!url || strpbrk(url," \r\n\t\\#") || strlen(url)>=3072) return false;
#ifdef W_HTTPS_FIXTURE
    return !strncmp(url,W_ORIGIN W_ASSET_PATH,sizeof(W_ORIGIN W_ASSET_PATH)-1);
#else
#define W_ASSETS "https://release-assets.githubusercontent.com/"
#define W_OBJECTS "https://objects.githubusercontent.com/"
    return !strncmp(url,W_ASSETS,sizeof(W_ASSETS)-1) || !strncmp(url,W_OBJECTS,sizeof(W_OBJECTS)-1);
#endif
}

typedef struct {
    uint8_t *dst;
    size_t size,used;
    int64_t deadline;
    bool bad;
    char *location;
} WDownload;

static esp_err_t w_http_event(esp_http_client_event_t *e) {
    WDownload *s=(WDownload*)e->user_data;
    int code=esp_http_client_get_status_code(e->client);
    if(esp_timer_get_time()>s->deadline) s->bad=true;
    if(e->event_id==HTTP_EVENT_ON_HEADER && e->header_key && !strcasecmp(e->header_key,"Location")) {
        if(!s->location || s->location[0] || !w_redirect(e->header_value)) s->bad=true;
        else strcpy(s->location,e->header_value);
    }
    if(e->event_id==HTTP_EVENT_ON_DATA && code==200) {
        if(e->data_len<0 || (size_t)e->data_len>s->size-s->used) s->bad=true;
        if(!s->bad) {
            memcpy(s->dst+s->used,e->data,e->data_len);
            s->used+=e->data_len;
        }
    }
#ifdef W_ABORT_TRANSFER
    // ESP-IDF ignores handler return values for data callbacks. Interrupt the
    // socket on an invalid stream, leaving cleanup to esp_http_client_perform.
    if(s->bad && (e->event_id==HTTP_EVENT_ON_DATA || e->event_id==HTTP_EVENT_ON_HEADER)) {
        int fd=esp_http_client_get_socket(e->client);
        if(fd>=0) shutdown(fd,SHUT_RDWR);
    }
#endif
    return s->bad?ESP_FAIL:ESP_OK;
}

// One GitHub release redirect, deliberately never to an arbitrary host or plain HTTP.
static inline int w_fetch(const char *url,void *dst,size_t size) {
    if(!w_clock()) return -4;
    char *location=(char*)calloc(3072,1);
    if(!location) return -1;
    WDownload s={(uint8_t*)dst,size,0,esp_timer_get_time()+180000000LL,false,location};
    int result=-2;
    for(int hop=0;hop<2;++hop) {
        esp_http_client_config_t cfg={};
        cfg.url=hop?location:url;
        cfg.event_handler=w_http_event;
        cfg.user_data=&s;
        cfg.user_agent="RaspiAudio-WROVER/1";
        cfg.buffer_size=4096;
        cfg.buffer_size_tx=3584;
        cfg.timeout_ms=15000;
        cfg.disable_auto_redirect=true;
#ifdef W_HTTPS_FIXTURE
        cfg.cert_pem=fixtureCA;
        cfg.common_name="github.com";
#else
        cfg.crt_bundle_attach=esp_crt_bundle_attach;
#endif
        esp_http_client_handle_t c=esp_http_client_init(&cfg);
        if(!c) {result=-1;break;}
        esp_err_t err=esp_http_client_perform(c);
        int status=esp_http_client_get_status_code(c);
        bool complete=esp_http_client_is_complete_data_received(c);
        esp_http_client_cleanup(c);
        if(err!=ESP_OK || s.bad) break;
        if(!hop && (status==302 || status==307) && location[0]) {
            s.location=NULL;
            continue;
        }
        result=status==200 ? ((s.used==size && complete)?200:-3) : (status>0?status:-2);
        break;
    }
    free(location);
    return result;
}
