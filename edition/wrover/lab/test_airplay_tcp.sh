#!/usr/bin/env bash
# Exercise the real AirPlay timing code with a deterministic TCP receive queue.
set -euo pipefail
cd "$(dirname "$0")"
src=${1:-../../targets/muse-radio/network_audio_components/airplay2/upstream/audio}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/freertos"
echo 'typedef int esp_err_t;' > "$tmp/esp_err.h"
echo 'typedef unsigned TickType_t;' > "$tmp/freertos/FreeRTOS.h"
echo 'typedef int portMUX_TYPE;' > "$tmp/freertos/portmacro.h"
echo 'typedef void *SemaphoreHandle_t;' > "$tmp/freertos/semphr.h"
echo 'int64_t esp_timer_get_time(void);' > "$tmp/esp_timer.h"
echo '#define ESP_LOGI(...)
#define ESP_LOGW(...)
#define ESP_LOGD(...)' > "$tmp/esp_log.h"
echo 'static bool ntp_clock_is_locked(void){return false;}
static bool ntp_clock_is_running(void){return false;}
static int64_t ntp_clock_get_offset_ns(void){return 0;}' > "$tmp/ntp_clock.h"
echo 'typedef struct {int64_t filtered_offset_ns,last_offset_ns;} ptp_stats_t;
static void ptp_clock_get_stats(ptp_stats_t *s){*s=(ptp_stats_t){0};}
static uint64_t ptp_clock_get_master_clock_id(void){return 77;}
static int64_t ptp_clock_get_offset_ns(void){return 0;}
static bool ptp_clock_is_locked(void){return true;}' > "$tmp/ptp_clock.h"
flags=()
if grep -q tcp_extra_us "$src/audio_timing.h"; then flags+=(-DCHECK_MARGIN); fi
cc "${flags[@]}" -std=c11 -O2 -Wall -Werror -Wno-unused-variable -Wno-unused-but-set-variable -DMNCAST_BT=1 -DMUSE_WROVER=1 -I"$tmp" -I"$src" \
   "$src/audio_timing.c" test_airplay_tcp.c -o "$tmp/timing"
"$tmp/timing"
