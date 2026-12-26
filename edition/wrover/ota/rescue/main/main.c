// Independent model-specific recovery. Never erase settings or accept a URL from a client.
#include <stdlib.h>
#include <stdio.h>
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_rom_sys.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/sockets.h"
#include "nvs_flash.h"
#include "WRelease.h"
#include "WFetch.h"

static EventGroupHandle_t ready;
static uint8_t scratch[4096];
static const esp_partition_t *player;
static WRelease release;
static nvs_handle_t state;
static uint32_t previous;
static bool dirty;

static void got_ip(void *arg, esp_event_base_t base, int32_t id, void *event) {
    xEventGroupSetBits(ready, BIT0);
}

static bool join(void) {
    nvs_handle_t config;
    char ssid[33]={0},pass[65]={0};
    size_t s=sizeof(ssid),p=sizeof(pass);
    if(nvs_open("mw64",NVS_READONLY,&config)!=ESP_OK) return false;
    bool ok=nvs_get_str(config,"ssid",ssid,&s)==ESP_OK && s>1 && s<=sizeof(ssid);
    esp_err_t err=nvs_get_str(config,"pass",pass,&p);
    nvs_close(config);
    if(!ok || (err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND)) return false;
    wifi_init_config_t init=WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable=0;
    wifi_config_t profile={0};
    memcpy(profile.sta.ssid,ssid,s-1);
    if(err==ESP_OK) memcpy(profile.sta.password,pass,p-1);
    ready=xEventGroupCreate();
    return ready && esp_netif_init()==ESP_OK && esp_event_loop_create_default()==ESP_OK &&
           esp_netif_create_default_wifi_sta() && esp_wifi_init(&init)==ESP_OK &&
           esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, got_ip, NULL)==ESP_OK &&
           esp_wifi_set_storage(WIFI_STORAGE_RAM)==ESP_OK && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK &&
           esp_wifi_set_config(WIFI_IF_STA,&profile)==ESP_OK && esp_wifi_start()==ESP_OK &&
           esp_wifi_connect()==ESP_OK &&
           (xEventGroupWaitBits(ready,BIT0,pdFALSE,pdTRUE,pdMS_TO_TICKS(20000))&BIT0);
}

static bool download(uint8_t *image) {
    char url[178];
    snprintf(url,sizeof(url),W_BASE "wrover-b%u/" BOARD_ID ".bin",(unsigned)release.version);
    int status=w_fetch(url,image,release.length);
    esp_rom_printf("MW: transfer %d\n",status);
    if(status!=200) return false;
    uint8_t digest[32];
    return image[0]==0xe9 && !image[12] && !image[13] &&
           mbedtls_sha256(image,release.length,digest,0)==0 && !memcmp(digest,release.digest,32);
}

static bool verify_flash(void) {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok=mbedtls_sha256_starts(&ctx,0)==0;
    for(uint32_t pos=0;ok && pos<release.length;pos+=sizeof(scratch)) {
        uint32_t n=release.length-pos>sizeof(scratch)?sizeof(scratch):release.length-pos;
        ok=esp_partition_read(player,pos,scratch,n)==ESP_OK && mbedtls_sha256_update(&ctx,scratch,n)==0;
    }
    uint8_t digest[32];
    ok=ok && mbedtls_sha256_finish(&ctx,digest)==0 && !memcmp(digest,release.digest,32);
    mbedtls_sha256_free(&ctx);
    return ok;
}

static bool install(const uint8_t *image) {
    // Persist BEFORE any erase. After this point never select the old slot on error.
    if(nvs_set_u8(state,"writing",1)!=ESP_OK || nvs_commit(state)!=ESP_OK) return false;
    dirty=true;
    esp_ota_handle_t handle;
    if(esp_ota_begin(player,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK) return false;
    for(uint32_t pos=0;pos<release.length;pos+=sizeof(scratch)) {
        uint32_t n=release.length-pos>sizeof(scratch)?sizeof(scratch):release.length-pos;
        memcpy(scratch,image+pos,n);
        if(esp_ota_write(handle,scratch,n)!=ESP_OK) {
            esp_ota_abort(handle);
            return false;
        }
        if(pos+sizeof(scratch)==0x100000) {
            esp_rom_printf("MW: written 1 MiB\n");
#ifdef W_HTTPS_FIXTURE
            vTaskDelay(pdMS_TO_TICKS(500));
#endif
        }
    }
    return esp_ota_end(handle)==ESP_OK && verify_flash() && esp_ota_set_boot_partition(player)==ESP_OK;
}

static void reboot(unsigned seconds) {
    vTaskDelay(pdMS_TO_TICKS(seconds*1000));
    esp_restart();
}

void app_main(void) {
    esp_rom_printf("MW: Recovery %s\n",BOARD_ID);
    if(!w_layout(true) || nvs_flash_init()!=ESP_OK || nvs_open(W_NAMESPACE,NVS_READWRITE,&state)!=ESP_OK) {
        esp_rom_printf("MW: layout or NVS error\n");return;
    }
    player=w_part(ESP_PARTITION_SUBTYPE_APP_OTA_0,"player");
    uint8_t flag=0;
    esp_err_t err=nvs_get_u8(state,"writing",&flag);
    if(err!=ESP_OK && err!=ESP_ERR_NVS_NOT_FOUND) return;
    dirty=flag!=0;
    if(!w_read_plan(state,&release,&previous) || previous<64) {
        esp_rom_printf("MW: plan rejected\n");
    } else {
        esp_rom_printf("MW: approved B%u\n",(unsigned)release.version);
        uint8_t *image=heap_caps_malloc(release.length,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
        if(image && join() && download(image)) {
            esp_wifi_stop();
            esp_rom_printf("MW: staged and verified\n");
            bool ok=install(image);
            if(ok) {
                esp_rom_printf("MW: verified flash\n");
                reboot(1);
            }
        }
        free(image);
    }
    if(!dirty && esp_ota_set_boot_partition(player)==ESP_OK) {
        esp_rom_printf("MW: old player retained\n");
        reboot(2);
    }
    esp_rom_printf("MW: retry pending\n");
    reboot(30);
}
