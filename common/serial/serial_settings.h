#pragma once

#include <stddef.h>
#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

#define SERIAL_SETTINGS_RPC 0x80
typedef void (*serial_settings_tx)(uint8_t type, const uint8_t *data, size_t length);

/* Private Improv extension. Only exposes the device's own settings HTTP server. */
void serial_settings_handle(const uint8_t *rpc, size_t length, serial_settings_tx tx,
                            const char *profile, uint16_t http_port);
bool serial_settings_active(void);

#ifdef __cplusplus
}
#endif
