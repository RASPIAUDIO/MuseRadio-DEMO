// Link-size probe only. Never enable on hardware. No secrets, no prompt,
// no network activity or flash operations on boot. Keep both paths live
// in the linked image by reading a volatile flag outside the code paths.
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "esp_event.h"
#include "esp_netif.h"
#include "esp_ota_ops.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "lwip/sockets.h"
#include "mbedtls/sha256.h"
#include "nvs_flash.h"

static volatile bool run_probe;
static volatile bool passed;
static EventGroupHandle_t ready;

static void got_ip(void *arg, esp_event_base_t base, int32_t id, void *event) {
    xEventGroupSetBits(ready, BIT0);
}

static bool join(void) {
    wifi_init_config_t init = WIFI_INIT_CONFIG_DEFAULT();
    wifi_config_t profile = { .sta = { .ssid = "size-probe.invalid" } };
    ready = xEventGroupCreate();
    return ready && nvs_flash_init() == ESP_OK && esp_netif_init() == ESP_OK &&
           esp_event_loop_create_default() == ESP_OK && esp_netif_create_default_wifi_sta() &&
           esp_event_handler_register(IP_EVENT, IP_EVENT_STA_GOT_IP, got_ip, NULL) == ESP_OK &&
           esp_wifi_init(&init) == ESP_OK && esp_wifi_set_storage(WIFI_STORAGE_RAM) == ESP_OK &&
           esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK &&
           esp_wifi_set_config(WIFI_IF_STA, &profile) == ESP_OK &&
           esp_wifi_start() == ESP_OK && esp_wifi_connect() == ESP_OK &&
           (xEventGroupWaitBits(ready, BIT0, pdFALSE, pdTRUE, pdMS_TO_TICKS(20000)) & BIT0);
}

static bool consume(int fd, uint32_t length, const uint8_t expected[32]) {
    const esp_partition_t *target = esp_ota_get_next_update_partition(NULL);
    if (!target || !length || length > target->size) return false;
    esp_ota_handle_t ota;
    if (esp_ota_begin(target, length, &ota) != ESP_OK) return false;
    uint8_t data[1024], digest[32];
    mbedtls_sha256_context ctx;
    mbedtls_sha256_init(&ctx);
    bool ok = mbedtls_sha256_starts(&ctx, 0) == 0;
    while (ok && length) {
        size_t count = length < sizeof(data) ? length : sizeof(data);
        int n = recv(fd, data, count, 0);
        ok = n > 0 && mbedtls_sha256_update(&ctx, data, n) == 0 &&
             esp_ota_write(ota, data, n) == ESP_OK;
        if (ok) length -= n;
    }
    ok = ok && mbedtls_sha256_finish(&ctx, digest) == 0 &&
         memcmp(digest, expected, sizeof(digest)) == 0;
    mbedtls_sha256_free(&ctx);
    if (!ok) {
        esp_ota_abort(ota);
        return false;
    }
    return esp_ota_end(ota) == ESP_OK && esp_ota_set_boot_partition(target) == ESP_OK;
}

void app_main(void) {
    if (!run_probe || !join()) return;
    const struct sockaddr_in addr = {
        .sin_family = AF_INET, .sin_port = htons(8080), .sin_addr.s_addr = htonl(0xc0000201)
    };
    int fd = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
    if (fd < 0) return;
    struct timeval t = {.tv_sec = 10};
    static const uint8_t placeholder[32] = {0};
    passed = !setsockopt(fd, SOL_SOCKET, SO_RCVTIMEO, &t, sizeof(t)) &&
             !connect(fd, (const struct sockaddr *)&addr, sizeof(addr)) &&
             consume(fd, 0x300000, placeholder);
    close(fd);
}
