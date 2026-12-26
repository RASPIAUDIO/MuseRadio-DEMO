#pragma once
#include "MuseWroverProfile.h"
#include "WTrust.h"
#include <stdbool.h>
#include <stdint.h>
#include <string.h>
#include "esp_ota_ops.h"
#include "mbedtls/pk.h"
#include "mbedtls/sha256.h"
#include "nvs.h"

#if MUSE_WROVER_LUXE
#define W_BOARD_ID "W64-LUXE"
#elif MUSE_WROVER_PROTO
#define W_BOARD_ID "W64-PROT"
#elif MUSE_WROVER_MNCAST
#define W_BOARD_ID "W64-MNCA"
#else
#error Select a WROVER model
#endif
#define W_PLAYER 0xc0000
#define W_CAPACITY (0x400000-W_PLAYER)
#define W_NAMESPACE "mw-update"

// Little-endian, matches the Muse release envelope but deliberately NOT its target IDs.
typedef struct __attribute__((packed)) {
    uint8_t target[8];
    uint32_t version, length;
    uint8_t digest[32], sig_len, signature[72];
} WRelease;
typedef char W_size_check[sizeof(WRelease)==121 ? 1 : -1];

static inline bool w_valid(const WRelease *r) {
    if (memcmp(r->target, W_BOARD_ID, 8) || r->version<64 || r->version>999999 ||
        r->length<0x200000 || r->length>W_CAPACITY || r->sig_len<8 || r->sig_len>72) return false;
    for (unsigned i=r->sig_len;i<72;++i) if (r->signature[i]) return false;
    uint8_t digest[32];
    mbedtls_pk_context pk;
    mbedtls_pk_init(&pk);
    bool ok = mbedtls_sha256((const uint8_t *)r,48,digest,0)==0 &&
        mbedtls_pk_parse_public_key(&pk,releaseKey,sizeof(releaseKey))==0 &&
        mbedtls_pk_verify(&pk,MBEDTLS_MD_SHA256,digest,32,r->signature,r->sig_len)==0;
    mbedtls_pk_free(&pk);
    return ok;
}

static inline const esp_partition_t *w_part(esp_partition_subtype_t subtype, const char* name) {
    return esp_partition_find_first(ESP_PARTITION_TYPE_APP,subtype,name);
}

static inline bool w_layout(bool in_recovery) {
    const esp_partition_t *self=esp_ota_get_running_partition();
    const esp_partition_t *r=w_part(ESP_PARTITION_SUBTYPE_APP_FACTORY,"factory");
    const esp_partition_t *app=w_part(ESP_PARTITION_SUBTYPE_APP_OTA_0,"player");
    const esp_partition_t *ota=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_OTA,"otadata");
    const esp_partition_t *nvs=esp_partition_find_first(ESP_PARTITION_TYPE_DATA,ESP_PARTITION_SUBTYPE_DATA_NVS,"nvs");
    return self && app && r && ota && nvs && r->address==0x10000 && r->size==W_PLAYER-0x10000 &&
        app->address==W_PLAYER && app->size==W_CAPACITY && ota->address==0xd000 && ota->size==8192 &&
        nvs->address==0x9000 && nvs->size==0x4000 && self->address==(in_recovery?r:app)->address;
}

static inline bool w_read_plan(nvs_handle_t n,WRelease *r,uint32_t *from) {
    size_t len=sizeof(*r);
    return nvs_get_u32(n,"running",from)==ESP_OK &&
           nvs_get_blob(n,"plan",r,&len)==ESP_OK && len==sizeof(*r) &&
           r->version>*from && w_valid(r);
}
