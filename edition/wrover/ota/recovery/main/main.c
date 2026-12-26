// ESP-EMU lab. Only accepts an image pinned by the isolated test fixture
// before boot. No production trust anchor, public service or end-user UI.
#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include "esp_event.h"
#include "esp_heap_caps.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_rom_sys.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/sockets.h"
#include "mbedtls/sha256.h"
#include "nvs_flash.h"

static EventGroupHandle_t ready;
static uint8_t scratch[4096];
static const esp_partition_t *player;
static uint32_t length;
static uint8_t pin[32];
static char board[24];

static bool plan(void) {
    const esp_partition_t *self = esp_ota_get_running_partition();
    player = esp_partition_find_first(ESP_PARTITION_TYPE_APP, ESP_PARTITION_SUBTYPE_APP_OTA_0, "player");
    const esp_partition_t *ota = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, ESP_PARTITION_SUBTYPE_DATA_OTA, "otadata");
    if (!self || self->subtype != ESP_PARTITION_SUBTYPE_APP_FACTORY || self->address != 0x10000 ||
        self->size != 0xa0000 || !player || player->address != 0xb0000 || player->size != 0x350000 ||
        !ota || ota->address != 0xd000 || ota->size != 8192) return false;

    nvs_handle_t nvs;
    if (nvs_flash_init()!=ESP_OK || nvs_open("lab_ota",NVS_READONLY,&nvs)!=ESP_OK) return false;
    size_t count = sizeof(pin), chars = sizeof(board);
    bool ok = nvs_get_str(nvs,"board",board,&chars)==ESP_OK &&
              (!strcmp(board,"muse-luxe") || !strcmp(board,"mangacast-wrover")) &&
              nvs_get_u32(nvs,"length",&length)==ESP_OK && length>=4096 && length<=player->size &&
              nvs_get_blob(nvs,"pin",pin,&count)==ESP_OK && count==sizeof(pin);
    nvs_close(nvs);
    return ok;
}

static void got_ip(void *arg, esp_event_base_t base, int32_t id, void *event) {
    xEventGroupSetBits(ready, BIT0);
}

static bool join(void) {
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    init.nvs_enable = 0;
    wifi_config_t profile = { .sta = { .ssid = "raspiaudio-lab", .password = "emulation-only" } };
    ready = xEventGroupCreate();
    return ready && esp_netif_init() == ESP_OK && esp_event_loop_create_default() == ESP_OK &&
           esp_netif_create_default_wifi_sta() && esp_wifi_init(&init) == ESP_OK &&
           esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, got_ip, NULL) == ESP_OK &&
           esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK && esp_wifi_set_mode(WIFI_MODE_STA)==ESP_OK &&
           esp_wifi_set_config(WIFI_IF_STA,&profile)==ESP_OK && esp_wifi_start()==ESP_OK &&
           esp_wifi_connect()==ESP_OK &&
           (xEventGroupWaitBits(ready, BIT0, pdFALSE, pdTRUE, pdMS_TO_TICKS(18000)) & BIT0);
}

static bool fetch(int fd, uint8_t *image) {
    uint32_t header=0;
    if (recv(fd,&header,sizeof(header),MSG_WAITALL)!=sizeof(header) || ntohl(header)!=length) return false;
    for (uint32_t pos=0; pos<length;) {
        unsigned n = length-pos > sizeof(scratch) ? sizeof(scratch) : length-pos;
        int got=recv(fd,image+pos,n,0);
        if (got<=0) return false;
        pos+=(unsigned)got;
    }
    // Never use a checksum supplied by the file server as proof of trust.
    uint8_t digest[32];
    return image[0]==0xe9 && !image[12] && !image[13] &&
           mbedtls_sha256(image,length,digest,0)==0 && !memcmp(digest,pin,sizeof(pin));
}

static bool download(uint8_t *image) {
    const struct sockaddr_in addr = {.sin_family=AF_INET,.sin_port=htons(8099),.sin_addr.s_addr=htonl(0x0a590001)};
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return false;
    struct timeval t = {.tv_sec=12};
    bool ok = !setsockopt(fd,SOL_SOCKET,SO_RCVTIMEO,&t,sizeof(t)) &&
              !connect(fd,(const struct sockaddr *)&addr,sizeof(addr)) &&
              send(fd,board,strlen(board)+1,0)==strlen(board)+1 && fetch(fd,image);
    close(fd);
    return ok;
}

static bool verify_flash(void) {
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok = mbedtls_sha256_starts(&ctx,0)==0;
    for (uint32_t pos=0; ok && pos<length; pos+=sizeof(scratch)) {
        uint32_t n=length-pos>sizeof(scratch)?sizeof(scratch):length-pos;
        ok = esp_partition_read(player,pos,scratch,n)==ESP_OK &&
             mbedtls_sha256_update(&ctx,scratch,n)==0;
    }
    uint8_t digest[32];
    ok = ok && mbedtls_sha256_finish(&ctx,digest)==0 && !memcmp(digest,pin,sizeof(pin));
    mbedtls_sha256_free(&ctx);
    return ok;
}

static bool install(const uint8_t *image) {
    esp_ota_handle_t handle;
    if (esp_ota_begin(player,OTA_WITH_SEQUENTIAL_WRITES,&handle)!=ESP_OK) return false;
    for (uint32_t pos=0; pos<length; pos+=sizeof(scratch)) {
        uint32_t n=length-pos>sizeof(scratch)?sizeof(scratch):length-pos;
        // Internal buffer stays accessible while ESP32 flash caches are disabled.
        memcpy(scratch,image+pos,n);
        if (esp_ota_write(handle,scratch,n)!=ESP_OK) {
            esp_ota_abort(handle);
            return false;
        }
        if (pos==0x100000) {
            esp_rom_printf("LAB: WRITING\n");
            vTaskDelay(pdMS_TO_TICKS(300));
        }
    }
    return esp_ota_end(handle)==ESP_OK && verify_flash() &&
           esp_ota_set_boot_partition(player)==ESP_OK;
}

void app_main(void) {
    esp_rom_printf("LAB: RECOVERY\n");
    if (!plan()) {esp_rom_printf("LAB: WRONG PLAN\n");return;}
    uint8_t *image=heap_caps_malloc(length,MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!image) {esp_rom_printf("LAB: MEMORY\n");return;}
    if (!join()) {esp_rom_printf("LAB: WIFI\n");free(image);return;}
    if (!download(image)) {esp_rom_printf("LAB: REJECTED\n");free(image);return;}
    esp_wifi_stop();
    esp_rom_printf("LAB: PIN OK\n");
    bool ok=install(image);
    free(image);
    if (!ok) {esp_rom_printf("LAB: WRITE FAILED\n");return;}
    // The test harness cuts power and cold boots this same disposable chip.
    esp_rom_printf("LAB: VERIFIED\n");
}
