/*
 * SPDX-FileCopyrightText: 2023-2024 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#include <string.h>
#include <stdatomic.h>
#include <inttypes.h>
#include <ctype.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_private/usb_phy.h"
#include "esp_timer.h"
#include "tusb.h"
#if CFG_TUD_CDC
#include "esp_system.h"
#include "soc/soc.h"
#if CONFIG_IDF_TARGET_ESP32S3
#include "soc/rtc_cntl_reg.h"
#include "esp32s3/rom/usb/chip_usb_dw_wrapper.h"
#include "esp32s3/rom/usb/usb_persist.h"
#endif
#endif
#include "uac_config.h"
#include "usb_device_uac.h"
#include "uac_descriptors.h"

static const char *TAG = "usbd_uac";

const uint32_t sample_rates[] = {DEFAULT_SAMPLE_RATE};

#define N_SAMPLE_RATES  TU_ARRAY_SIZE(sample_rates)
#define HID_REPORT_ID_CONSUMER_CONTROL 1

enum {
    VOLUME_CTRL_0_DB = 0,
    VOLUME_CTRL_10_DB = 2560,
    VOLUME_CTRL_20_DB = 5120,
    VOLUME_CTRL_30_DB = 7680,
    VOLUME_CTRL_40_DB = 10240,
    VOLUME_CTRL_50_DB = 12800,
    VOLUME_CTRL_60_DB = 15360,
    VOLUME_CTRL_70_DB = 17920,
    VOLUME_CTRL_80_DB = 20480,
    VOLUME_CTRL_90_DB = 23040,
    VOLUME_CTRL_100_DB = 25600,
    VOLUME_CTRL_SILENCE = 0x8000,
};

// Resolution per format
const uint8_t spk_resolutions_per_format[CFG_TUD_AUDIO_FUNC_1_N_FORMATS] = {CFG_TUD_AUDIO_FUNC_1_FORMAT_1_RESOLUTION_RX};
const uint8_t mic_resolutions_per_format[CFG_TUD_AUDIO_FUNC_1_N_FORMATS] = {CFG_TUD_AUDIO_FUNC_1_FORMAT_1_RESOLUTION_TX};

typedef struct {
    usb_phy_handle_t phy_hdl;
    uac_device_config_t user_cfg;
    int8_t mute[CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX + 1];         // +1 for master channel 0
    int16_t volume[CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX + 1];      // +1 for master channel 0
    int16_t mic_buf1[CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ / 2];  // Buffer for microphone data
    int16_t mic_buf2[CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ / 2];  // Buffer for microphone data
    int16_t spk_buf[CFG_TUD_AUDIO_FUNC_1_EP_OUT_SW_BUF_SZ / 2];  // Buffer for speaker data
    int16_t *mic_buf_write;                                      // Pointer to the buffer to write to
    int16_t *mic_buf_read;                                       // Pointer to the buffer to read from
    int spk_data_size;                                           // Speaker data size received in the last frame
    int mic_data_size;
    int spk_itf_num;
    int mic_itf_num;
    uint8_t spk_resolution;
    uint8_t mic_resolution;
    uint32_t current_sample_rate;                                // Current resolution, update on format change
    TaskHandle_t mic_task_handle;
    TaskHandle_t spk_task_handle;
    size_t spk_bytes_per_ms;
    size_t mic_bytes_per_ms;
    size_t spk_bytes_per_frame;
    size_t mic_bytes_per_frame;
    uint32_t spk_frame_accum;
    uint32_t mic_frame_accum;
    atomic_bool spk_active;
    bool mic_active;
} uac_device_t;

static uac_device_t *s_uac_device = NULL;
static portMUX_TYPE s_mux = portMUX_INITIALIZER_UNLOCKED;
#define UAC_ENTER_CRITICAL()    portENTER_CRITICAL(&s_mux)
#define UAC_EXIT_CRITICAL()     portEXIT_CRITICAL(&s_mux)

#if ENABLE_MUSE_LMS
#include "muse_usb_level.h"
static uint8_t pending_controls;
static bool have_volume;
static uint32_t status_sent, status_read, status_done;
void tud_audio_int_done_cb(uint8_t port) { (void)port; __atomic_fetch_add(&status_done, 1, __ATOMIC_RELAXED); }
uint32_t muse_usb_status(unsigned field) {
    return __atomic_load_n(field==0 ? &status_sent : field==1 ? &status_done : &status_read, __ATOMIC_RELAXED);
}
bool muse_usb_speaker_open(void) {
    return s_uac_device && atomic_load(&s_uac_device->spk_active);
}
bool muse_usb_host_connected(void) {
    // A configured host can be silent and have both audio endpoints closed.
    // Power from a wall adapter alone does not configure the device.
    return s_uac_device && tud_mounted() && !tud_suspended();
}
int muse_usb_host_level(void) {
    if (!s_uac_device) return -1;
    UAC_ENTER_CRITICAL();
    const int16_t db = s_uac_device->volume[0];
    const bool known = have_volume, muted = s_uac_device->mute[0];
    UAC_EXIT_CRITICAL();
    if (!known) return muted ? 256 : -1;
    return (int)muse_usb_percent(db) | (muted ? 256 : 0);
}
static void pump_audio_controls(void) {
    if (!tud_mounted() || tud_suspended()) return;
    UAC_ENTER_CRITICAL();
    const uint8_t mask = pending_controls & 1 ? 1 : pending_controls & 2;
    pending_controls &= ~mask;
    UAC_EXIT_CRITICAL();
    if (!mask) return;
    const audio_interrupt_data_t msg = {
        .bInfo = 0, .bAttribute = AUDIO_CS_REQ_CUR,
        .wValue = tu_htole16((mask == 1 ? AUDIO_FU_CTRL_VOLUME : AUDIO_FU_CTRL_MUTE) << 8),
        .wIndex = tu_htole16((UAC2_ENTITY_SPK_FEATURE_UNIT << 8) | ITF_NUM_AUDIO_CONTROL)
    };
    if (tud_audio_int_write(&msg)) {
        __atomic_fetch_add(&status_sent, 1, __ATOMIC_RELAXED);
    } else {
        UAC_ENTER_CRITICAL();
        pending_controls |= mask;
        UAC_EXIT_CRITICAL();
    }
}
#define MUSE_DB_STEP 32
#else
#define MUSE_DB_STEP 256
#endif
static int16_t volume_percent_to_uac_db(uint32_t volume)
{
    if (volume > 100) {
        volume = 100;
    }
#if ENABLE_MUSE_LMS
    return muse_usb_db(volume);
#else
    return (int16_t)(((int32_t)volume - 100) * 128);
#endif
}

static size_t spk_bytes_for_ms(uint32_t interval_ms, uint32_t *next_accum)
{
    if (!s_uac_device || !next_accum || s_uac_device->spk_bytes_per_frame == 0 || interval_ms == 0) {
        return 0;
    }

    uint64_t frames_q = (uint64_t)s_uac_device->spk_frame_accum +
                        (uint64_t)s_uac_device->current_sample_rate * interval_ms;
    size_t frames = (size_t)(frames_q / 1000);
    *next_accum = (uint32_t)(frames_q % 1000);
    return frames * s_uac_device->spk_bytes_per_frame;
}

static size_t mic_bytes_for_ms(uint32_t interval_ms, uint32_t *next_accum)
{
    if (!s_uac_device || !next_accum || s_uac_device->mic_bytes_per_frame == 0 || interval_ms == 0) {
        return 0;
    }

    uint64_t frames_q = (uint64_t)s_uac_device->mic_frame_accum +
                        (uint64_t)s_uac_device->current_sample_rate * interval_ms;
    size_t frames = (size_t)(frames_q / 1000);
    *next_accum = (uint32_t)(frames_q % 1000);
    return frames * s_uac_device->mic_bytes_per_frame;
}

static void usb_phy_init(void)
{
    // Configure USB PHY
    usb_phy_config_t phy_conf = {
        .controller = USB_PHY_CTRL_OTG,
        .otg_mode = USB_OTG_MODE_DEVICE,
        .target = USB_PHY_TARGET_INT,
#if CONFIG_TINYUSB_RHPORT_HS
        .otg_speed = USB_PHY_SPEED_HIGH,
#endif
    };
    usb_new_phy(&phy_conf, &s_uac_device->phy_hdl);
}

#if ENABLE_MUSE_LMS && CFG_TUD_CDC
// Only the USB task may start an IN transaction. Queue replies from the
// application and HTTP tasks, which can run on a different CPU. A short
// packet always terminates a Windows read (no full-packet/ZLP race).
static portMUX_TYPE cdc_lock = portMUX_INITIALIZER_UNLOCKED;
static uint8_t cdc_ring[1536];
static size_t cdc_head, cdc_used;
static bool cdc_sending;

static size_t enqueue_cdc(const uint8_t *data, size_t len)
{
    portENTER_CRITICAL(&cdc_lock);
    if (len > sizeof cdc_ring - cdc_used) len = sizeof cdc_ring - cdc_used;
    size_t pos = (cdc_head + cdc_used) % sizeof cdc_ring;
    size_t first = sizeof cdc_ring - pos;
    if (first > len) first = len;
    memcpy(cdc_ring + pos, data, first);
    memcpy(cdc_ring, data + first, len - first);
    cdc_used += len;
    portEXIT_CRITICAL(&cdc_lock);
    return len;
}

void tud_cdc_tx_complete_cb(uint8_t itf)
{
    if (itf == 0) cdc_sending = false;
}

static void pump_cdc(void)
{
    if (!tud_cdc_connected()) {
        portENTER_CRITICAL(&cdc_lock);
        cdc_head = cdc_used = 0;
        portEXIT_CRITICAL(&cdc_lock);
        if (!tud_mounted()) cdc_sending = false;
        return;
    }
    if (cdc_sending) return;
    uint8_t packet[63];
    portENTER_CRITICAL(&cdc_lock);
    size_t count = cdc_used > sizeof packet ? sizeof packet : cdc_used;
    for (size_t i = 0; i < count; ++i) packet[i] = cdc_ring[(cdc_head + i) % sizeof cdc_ring];
    portEXIT_CRITICAL(&cdc_lock);
    if (!count) return;
    size_t sent = tud_cdc_write(packet, count);
    cdc_sending = tud_cdc_write_flush() > 0;
    portENTER_CRITICAL(&cdc_lock);
    cdc_head = (cdc_head + sent) % sizeof cdc_ring;
    cdc_used -= sent;
    portEXIT_CRITICAL(&cdc_lock);
}
#endif

static void tusb_device_task(void *arg)
{
    while (1) {
#if ENABLE_MUSE_LMS && CFG_TUD_CDC
        tud_task_ext(1, false);
        pump_audio_controls();
        pump_cdc();
#else
        tud_task();
#endif
    }
}

#if !CONFIG_USB_DEVICE_UAC_AS_PART
// Invoked when device is mounted
void tud_mount_cb(void)
{
    s_uac_device->spk_active = false;
    s_uac_device->mic_active = false;
    ESP_LOGI(TAG, "USB mounted");
}

// Invoked when device is unmounted
void tud_umount_cb(void)
{
    if (s_uac_device) s_uac_device->spk_active = false;
    ESP_LOGI(TAG, "USB unmounted");
}

// Invoked when usb bus is suspended
// remote_wakeup_en : if host allow us to perform remote wakeup
// Within 7ms, device must draw an average of current less than 2.5 mA from bus
void tud_suspend_cb(bool remote_wakeup_en)
{
    (void)remote_wakeup_en;
    s_uac_device->spk_active = false;
    s_uac_device->mic_active = false;
    ESP_LOGI(TAG, "USB suspended");
}

// Invoked when usb bus is resumed
void tud_resume_cb(void)
{
    ESP_LOGI(TAG, "USB resumed");
}
#endif

// Helper for clock get requests
static bool tud_audio_clock_get_request(uint8_t rhport, audio_control_request_t const *request)
{
    TU_ASSERT(request->bEntityID == UAC2_ENTITY_CLOCK);

    if (request->bControlSelector == AUDIO_CS_CTRL_SAM_FREQ) {
        if (request->bRequest == AUDIO_CS_REQ_CUR) {
            TU_LOG1("Clock get current freq %lu\r\n", s_uac_device->current_sample_rate);
            audio_control_cur_4_t curf = { (int32_t) tu_htole32(s_uac_device->current_sample_rate) };
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)request, &curf, sizeof(curf));
        } else if (request->bRequest == AUDIO_CS_REQ_RANGE) {
            audio_control_range_4_n_t(N_SAMPLE_RATES) rangef = {
                .wNumSubRanges = tu_htole16(N_SAMPLE_RATES)
            };
            TU_LOG1("Clock get %d freq ranges\r\n", N_SAMPLE_RATES);
            for (uint8_t i = 0; i < N_SAMPLE_RATES; i++) {
                rangef.subrange[i].bMin = (int32_t) sample_rates[i];
                rangef.subrange[i].bMax = (int32_t) sample_rates[i];
                rangef.subrange[i].bRes = 0;
                TU_LOG1("Range %d (%d, %d, %d)\r\n", i, (int)rangef.subrange[i].bMin, (int)rangef.subrange[i].bMax, (int)rangef.subrange[i].bRes);
            }

            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)request, &rangef, sizeof(rangef));
        }
    } else if (request->bControlSelector == AUDIO_CS_CTRL_CLK_VALID && request->bRequest == AUDIO_CS_REQ_CUR) {
        audio_control_cur_1_t cur_valid = {
            .bCur = 1
        };
        TU_LOG1("Clock get is valid %u\r\n", cur_valid.bCur);
        return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)request, &cur_valid, sizeof(cur_valid));
    }

    TU_LOG1("Clock get request not supported, entity = %u, selector = %u, request = %u\r\n", request->bEntityID, request->bControlSelector, request->bRequest);
    return false;
}

// Helper for clock set requests
static bool tud_audio_clock_set_request(uint8_t rhport, audio_control_request_t const *request, uint8_t const *buf)
{
    (void)rhport;

    TU_ASSERT(request->bEntityID == UAC2_ENTITY_CLOCK);
    TU_VERIFY(request->bRequest == AUDIO_CS_REQ_CUR);

    if (request->bControlSelector == AUDIO_CS_CTRL_SAM_FREQ) {
        TU_VERIFY(request->wLength == sizeof(audio_control_cur_4_t));

        uint32_t target_sample_rate = (uint32_t)((audio_control_cur_4_t const *)buf)->bCur;
        TU_LOG1("Clock set current freq: %ld\r\n", target_sample_rate);

        if (target_sample_rate != s_uac_device->current_sample_rate) {
            // For now, we only support one sample rate
            return false;
        }

        return true;
    } else {
        TU_LOG1("Clock set request not supported, entity = %u, selector = %u, request = %u\r\n",
                request->bEntityID, request->bControlSelector, request->bRequest);
        return false;
    }
}

#if CFG_TUD_AUDIO_ENABLE_FEEDBACK_EP
void tud_audio_feedback_params_cb(uint8_t func_id, uint8_t alt_itf, audio_feedback_params_t* feedback_param)
{
    (void)func_id;
    (void)alt_itf;
    // Set feedback method to fifo counting
    feedback_param->method = AUDIO_FEEDBACK_METHOD_FIFO_COUNT;
    feedback_param->sample_freq = s_uac_device->current_sample_rate;

    ESP_LOGD(TAG, "Feedback method: %d, sample freq: %"PRIu32"", feedback_param->method, feedback_param->sample_freq);
}

#endif
// Helper for feature unit get requests
static bool tud_audio_feature_unit_get_request(uint8_t rhport, audio_control_request_t const *request)
{
    TU_ASSERT(request->bEntityID == UAC2_ENTITY_SPK_FEATURE_UNIT);
    TU_VERIFY(request->bChannelNumber <= CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX);

#if ENABLE_MUSE_LMS
    if (request->bRequest == AUDIO_CS_REQ_CUR) __atomic_fetch_add(&status_read, 1, __ATOMIC_RELAXED);
#endif
    if (request->bControlSelector == AUDIO_FU_CTRL_MUTE && request->bRequest == AUDIO_CS_REQ_CUR) {
        audio_control_cur_1_t mute1 = {
            .bCur = s_uac_device->mute[request->bChannelNumber]
        };
        TU_LOG1("Get channel %u mute %d\r\n", request->bChannelNumber, mute1.bCur);
        return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)request, &mute1, sizeof(mute1));
    } else if (UAC2_ENTITY_SPK_FEATURE_UNIT && request->bControlSelector == AUDIO_FU_CTRL_VOLUME) {
        if (request->bRequest == AUDIO_CS_REQ_RANGE) {
            audio_control_range_2_n_t(1) range_vol = {
                .wNumSubRanges = tu_htole16(1),
                .subrange[0] = { .bMin = tu_htole16(-VOLUME_CTRL_50_DB), tu_htole16(VOLUME_CTRL_0_DB), tu_htole16(MUSE_DB_STEP) }
            };
            TU_LOG1("Get channel %u volume range (%d, %d, %u) dB\r\n", request->bChannelNumber,
                    range_vol.subrange[0].bMin / 256, range_vol.subrange[0].bMax / 256, range_vol.subrange[0].bRes / 256);
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)request, &range_vol, sizeof(range_vol));
        } else if (request->bRequest == AUDIO_CS_REQ_CUR) {
            audio_control_cur_2_t cur_vol = {
                .bCur = tu_htole16(s_uac_device->volume[request->bChannelNumber])
            };
            TU_LOG1("Get channel %u volume %d dB\r\n", request->bChannelNumber, cur_vol.bCur / 256);
            return tud_audio_buffer_and_schedule_control_xfer(rhport, (tusb_control_request_t const *)request, &cur_vol, sizeof(cur_vol));
        }
    }
    TU_LOG1("Feature unit get request not supported, entity = %u, selector = %u, request = %u\r\n",
            request->bEntityID, request->bControlSelector, request->bRequest);

    return false;
}

static bool tud_audio_feature_unit_set_request(uint8_t rhport, audio_control_request_t const *request, uint8_t const *buf)
{
    (void)rhport;

    TU_ASSERT(request->bEntityID == UAC2_ENTITY_SPK_FEATURE_UNIT);
    TU_VERIFY(request->bChannelNumber <= CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX);
    TU_VERIFY(request->bRequest == AUDIO_CS_REQ_CUR);

    if (request->bControlSelector == AUDIO_FU_CTRL_MUTE) {
        TU_VERIFY(request->wLength == sizeof(audio_control_cur_1_t));
        s_uac_device->mute[request->bChannelNumber] = ((audio_control_cur_1_t const *)buf)->bCur;
        TU_LOG1("Set speaker channel %d Mute: %d\r\n", request->bChannelNumber, s_uac_device->mute[request->bChannelNumber]);
        if (s_uac_device->user_cfg.set_mute_cb) {
            s_uac_device->user_cfg.set_mute_cb(s_uac_device->mute[request->bChannelNumber], s_uac_device->user_cfg.cb_ctx);
        }

        return true;
    } else if (request->bControlSelector == AUDIO_FU_CTRL_VOLUME) {
        TU_VERIFY(request->wLength == sizeof(audio_control_cur_2_t));
        UAC_ENTER_CRITICAL();
        s_uac_device->volume[request->bChannelNumber] = ((audio_control_cur_2_t const *)buf)->bCur;
#if ENABLE_MUSE_LMS
        have_volume = true;
#endif
        UAC_EXIT_CRITICAL();
        int volume_db = s_uac_device->volume[request->bChannelNumber] / 256; // Convert to dB
#if ENABLE_MUSE_LMS
        int volume = muse_usb_percent(s_uac_device->volume[request->bChannelNumber]);
        (void)volume_db;
#else
        int volume = (volume_db + 50) * 2;
#endif
        TU_LOG1("Set speaker channel %d volume: %d dB (%d)\r\n", request->bChannelNumber, volume_db, volume);
        if (s_uac_device->user_cfg.set_volume_cb) {
            s_uac_device->user_cfg.set_volume_cb(volume, s_uac_device->user_cfg.cb_ctx);
        }
        return true;
    } else {
        TU_LOG1("Feature unit set request not supported, entity = %u, selector = %u, request = %u\r\n",
                request->bEntityID, request->bControlSelector, request->bRequest);
        return false;
    }
}

//--------------------------------------------------------------------+
// Application Callback API Implementations
//--------------------------------------------------------------------+

// Invoked when audio class specific get request received for an entity
bool tud_audio_get_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    audio_control_request_t const *request = (audio_control_request_t const *)p_request;

    if (request->bEntityID == UAC2_ENTITY_CLOCK) {
        return tud_audio_clock_get_request(rhport, request);
    }
    if (request->bEntityID == UAC2_ENTITY_SPK_FEATURE_UNIT) {
        return tud_audio_feature_unit_get_request(rhport, request);
    } else {
        TU_LOG1("Get request not handled, entity = %d, selector = %d, request = %d\r\n",
                request->bEntityID, request->bControlSelector, request->bRequest);
    }
    return false;
}

// Invoked when audio class specific set request received for an entity
bool tud_audio_set_req_entity_cb(uint8_t rhport, tusb_control_request_t const *p_request, uint8_t *buf)
{
    audio_control_request_t const *request = (audio_control_request_t const *)p_request;

    if (request->bEntityID == UAC2_ENTITY_SPK_FEATURE_UNIT) {
        return tud_audio_feature_unit_set_request(rhport, request, buf);
    }
    if (request->bEntityID == UAC2_ENTITY_CLOCK) {
        return tud_audio_clock_set_request(rhport, request, buf);
    }
    TU_LOG1("Set request not handled, entity = %d, selector = %d, request = %d\r\n",
            request->bEntityID, request->bControlSelector, request->bRequest);

    return false;
}

bool tud_audio_set_itf_close_EP_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    (void)rhport;

    uint8_t const itf = tu_u16_low(tu_le16toh(p_request->wIndex));
    uint8_t const alt = tu_u16_low(tu_le16toh(p_request->wValue));

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX
    if (s_uac_device->spk_itf_num == itf && alt == 0) {
        TU_LOG2("Speaker interface closed");
        s_uac_device->spk_data_size = 0;
        s_uac_device->spk_active = false;
    }
#endif

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX
    if (s_uac_device->mic_itf_num == itf && alt == 0) {
        TU_LOG2("Microphone interface closed");
        s_uac_device->mic_data_size = 0;
        s_uac_device->mic_active = false;
    }
#endif

    return true;
}

bool tud_audio_set_itf_cb(uint8_t rhport, tusb_control_request_t const *p_request)
{
    (void)rhport;
    uint8_t const itf = tu_u16_low(tu_le16toh(p_request->wIndex));
    uint8_t const alt = tu_u16_low(tu_le16toh(p_request->wValue));

    TU_LOG2("Set interface %d alt %d\r\n", itf, alt);

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX
    if (s_uac_device->spk_itf_num == itf && alt != 0) {
        s_uac_device->spk_data_size = 0;
        s_uac_device->spk_resolution = spk_resolutions_per_format[alt - 1];
        s_uac_device->spk_active = true;
        s_uac_device->spk_bytes_per_frame = SPEAK_CHANNEL_NUM * s_uac_device->spk_resolution / 8;
        s_uac_device->spk_bytes_per_ms = (s_uac_device->current_sample_rate * s_uac_device->spk_bytes_per_frame) / 1000;
        s_uac_device->spk_frame_accum = 0;
        xTaskNotifyGive(s_uac_device->spk_task_handle);
        TU_LOG1("Speaker interface %d-%d opened", itf, alt);
        printf("Speaker interface %d-%d opened rate=%"PRIu32" frame_bytes=%u nominal_ms_bytes=%u\n",
               itf, alt, s_uac_device->current_sample_rate,
               (unsigned)s_uac_device->spk_bytes_per_frame,
               (unsigned)s_uac_device->spk_bytes_per_ms);
    }
#endif

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX
    if (s_uac_device->mic_itf_num == itf && alt != 0) {
        s_uac_device->mic_data_size = 0;
        s_uac_device->mic_resolution = mic_resolutions_per_format[alt - 1];
        s_uac_device->mic_active = true;
        s_uac_device->mic_bytes_per_frame = MIC_CHANNEL_NUM * s_uac_device->mic_resolution / 8;
        s_uac_device->mic_bytes_per_ms = (s_uac_device->current_sample_rate * s_uac_device->mic_bytes_per_frame) / 1000;
        s_uac_device->mic_frame_accum = 0;
        xTaskNotifyGive(s_uac_device->mic_task_handle);
        TU_LOG1("Microphone interface %d-%d opened", itf, alt);
        printf("Microphone interface %d-%d opened rate=%"PRIu32" frame_bytes=%u nominal_ms_bytes=%u\n",
               itf, alt, s_uac_device->current_sample_rate,
               (unsigned)s_uac_device->mic_bytes_per_frame,
               (unsigned)s_uac_device->mic_bytes_per_ms);
    }
#endif

    return true;
}

bool tud_audio_rx_done_post_read_cb(uint8_t rhport, uint16_t n_bytes_received, uint8_t func_id, uint8_t ep_out, uint8_t cur_alt_setting)
{
    (void)rhport;
    (void)func_id;
    (void)ep_out;
    (void)cur_alt_setting;

    static bool new_play = false;
    static int64_t last_time = 0;
    int64_t now = esp_timer_get_time();

    /**
     * @brief If no data is received for a certain period, it is considered as the initiation
     *        of a new audio transmission. At this point, the FIFO data is cleared, and a segment
     *        of data is buffered in the I2S.
     */
    if (last_time == 0 || now - last_time > (int64_t)CONFIG_UAC_SPK_NEW_PLAY_INTERVAL * 1000) {
        new_play = true;
        s_uac_device->spk_frame_accum = 0;
        tud_audio_clear_ep_out_ff();
    }
    last_time = now;

    int bytes_remained = tud_audio_available();

    uint32_t next_accum = s_uac_device->spk_frame_accum;
    size_t bytes_require = spk_bytes_for_ms(1, &next_accum);

    if (new_play) {
        /*!< Buffer a segment of data in the I2S and control the data size to be half of the UAC FIFO size. */
        const uint32_t prebuffer_ms = SPK_INTERVAL_MS > 1 ? (SPK_INTERVAL_MS / 2) : 1;
        bytes_require = spk_bytes_for_ms(prebuffer_ms, &next_accum);
        if (bytes_remained < bytes_require) {
            return true;
        }
        new_play = false;
    }

    if (bytes_require == 0 || bytes_remained < bytes_require) {
        return true;
    }

    s_uac_device->spk_data_size = tud_audio_read(s_uac_device->spk_buf, bytes_require);
    if (s_uac_device->spk_data_size > 0) {
        s_uac_device->spk_frame_accum = next_accum;
        xTaskNotifyGive(s_uac_device->spk_task_handle);
    }
    return true;
}

bool tud_audio_tx_done_pre_load_cb(uint8_t rhport, uint8_t itf, uint8_t ep_in, uint8_t cur_alt_setting)
{
    (void)rhport;
    (void)itf;
    (void)ep_in;
    (void)cur_alt_setting;
    size_t bytes_require = s_uac_device->mic_data_size > 0
                                ? (size_t)s_uac_device->mic_data_size
                                : CFG_TUD_AUDIO_FUNC_1_EP_IN_SW_BUF_SZ;

    tu_fifo_t *sw_in_fifo = tud_audio_get_ep_in_ff();
    uint16_t fifo_remained = tu_fifo_remaining(sw_in_fifo);
    if (fifo_remained < bytes_require) {
        return true;
    }

    // load data chunk by chunk
    UAC_ENTER_CRITICAL();
    if (s_uac_device->mic_data_size > 0) {
        tud_audio_write((void *)s_uac_device->mic_buf_read, s_uac_device->mic_data_size);
        s_uac_device->mic_data_size = 0;
    }
    UAC_EXIT_CRITICAL();

    return true;
}

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX
static void usb_spk_task(void *pvParam)
{
    while (1) {
        if (s_uac_device->spk_active == false) {
            ulTaskNotifyTake(pdFAIL, portMAX_DELAY);
            continue;
        }
        // clear the notification
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        if (s_uac_device->spk_data_size == 0) {
            continue;
        }
        // playback the data from the ring buffer chunk by chunk
        if (s_uac_device->user_cfg.output_cb) {
            s_uac_device->user_cfg.output_cb((uint8_t *)s_uac_device->spk_buf, s_uac_device->spk_data_size, s_uac_device->user_cfg.cb_ctx);
        }
        s_uac_device->spk_data_size = 0;
    }
}
#endif

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX
// The input callback needs a 2 KiB conversion buffer plus the I2S driver call stack.
#define MIC_TASK_STACK_BYTES (6 * 1024)

static void usb_mic_task(void *pvParam)
{
    TickType_t xLastWakeTime = xTaskGetTickCount();
    while (1) {
        if (s_uac_device->mic_active == false) {
            // clear the notification
            ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
            xLastWakeTime = xTaskGetTickCount();
            continue;
        }
        // clear the notification
        // read data from the microphone chunk by chunk
        uint32_t next_accum = s_uac_device->mic_frame_accum;
        size_t bytes_require = mic_bytes_for_ms(MIC_INTERVAL_MS, &next_accum);
        if (bytes_require == 0) {
            vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(MIC_INTERVAL_MS));
            continue;
        }
        if (s_uac_device->user_cfg.input_cb) {
            size_t bytes_read = 0;
            esp_err_t ret = s_uac_device->user_cfg.input_cb((uint8_t *)s_uac_device->mic_buf_write, bytes_require, &bytes_read, s_uac_device->user_cfg.cb_ctx);
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to read data from mic");
                continue;
            }
            int16_t *tmp_buf = s_uac_device->mic_buf_write;
            UAC_ENTER_CRITICAL();
            s_uac_device->mic_buf_write = s_uac_device->mic_buf_read;
            s_uac_device->mic_buf_read = tmp_buf;
            s_uac_device->mic_data_size = bytes_read;
            s_uac_device->mic_frame_accum = next_accum;
            UAC_EXIT_CRITICAL();
        }

        vTaskDelayUntil(&xLastWakeTime, pdMS_TO_TICKS(MIC_INTERVAL_MS));
    }
}
#endif

esp_err_t uac_device_init(uac_device_config_t *config)
{
    ESP_RETURN_ON_FALSE(config != NULL, ESP_ERR_INVALID_ARG, TAG, "config is NULL");
    if (s_uac_device != NULL) {
        s_uac_device->user_cfg.output_cb = config->output_cb;
        s_uac_device->user_cfg.input_cb = config->input_cb;
        s_uac_device->user_cfg.cb_ctx = config->cb_ctx;
        s_uac_device->user_cfg.set_mute_cb = config->set_mute_cb;
        s_uac_device->user_cfg.set_volume_cb = config->set_volume_cb;
        ESP_LOGW(TAG, "uac device already initialized, callbacks updated");
        return ESP_OK;
    }
    s_uac_device = calloc(1, sizeof(uac_device_t));
    ESP_RETURN_ON_FALSE(s_uac_device != NULL, ESP_ERR_NO_MEM, TAG, "Failed to allocate memory for uac device");
    atomic_init(&s_uac_device->spk_active, false);
    s_uac_device->user_cfg.output_cb = config->output_cb;
    s_uac_device->user_cfg.input_cb = config->input_cb;
    s_uac_device->user_cfg.cb_ctx = config->cb_ctx;
    s_uac_device->user_cfg.set_mute_cb = config->set_mute_cb;
    s_uac_device->user_cfg.set_volume_cb = config->set_volume_cb;
    s_uac_device->current_sample_rate = DEFAULT_SAMPLE_RATE;
#if ENABLE_MUSE_LMS
    s_uac_device->volume[0] = muse_usb_db(35);
    have_volume = true;
#endif
    s_uac_device->mic_buf_write = s_uac_device->mic_buf1;
    s_uac_device->mic_buf_read = s_uac_device->mic_buf2;

#if CONFIG_USB_DEVICE_UAC_AS_PART
    s_uac_device->spk_itf_num = config->spk_itf_num;
    s_uac_device->mic_itf_num = config->mic_itf_num;
#else
#if SPEAK_CHANNEL_NUM
    s_uac_device->spk_itf_num = ITF_NUM_AUDIO_STREAMING_SPK;
#endif
#if MIC_CHANNEL_NUM
    s_uac_device->mic_itf_num = ITF_NUM_AUDIO_STREAMING_MIC;
#endif
#endif

    BaseType_t ret_val;
    if (!config->skip_tinyusb_init) {
        usb_phy_init();
        bool usb_init = tusb_init();
        if (!usb_init) {
            ESP_LOGE(TAG, "USB Device Stack Init Fail");
            return ESP_FAIL;
        }
        ret_val = xTaskCreatePinnedToCore(tusb_device_task, "TinyUSB", 4096, NULL, CONFIG_UAC_TINYUSB_TASK_PRIORITY,
                                          NULL, CONFIG_UAC_TINYUSB_TASK_CORE == -1 ? tskNO_AFFINITY : CONFIG_UAC_TINYUSB_TASK_CORE);
        ESP_RETURN_ON_FALSE(ret_val == pdPASS, ESP_FAIL, TAG, "Failed to create TinyUSB task");
    }

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX
    ret_val = xTaskCreatePinnedToCore(usb_mic_task, "usb_mic_task", MIC_TASK_STACK_BYTES, NULL, CONFIG_UAC_MIC_TASK_PRIORITY,
                                      &s_uac_device->mic_task_handle, CONFIG_UAC_MIC_TASK_CORE == -1 ? tskNO_AFFINITY : CONFIG_UAC_MIC_TASK_CORE);
    ESP_RETURN_ON_FALSE(ret_val == pdPASS, ESP_FAIL, TAG, "Failed to create usb_mic task");
#endif

#if CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX
    ret_val = xTaskCreatePinnedToCore(usb_spk_task, "usb_spk_task", 4096, NULL, CONFIG_UAC_SPK_TASK_PRIORITY,
                                      &s_uac_device->spk_task_handle, CONFIG_UAC_SPK_TASK_CORE == -1 ? tskNO_AFFINITY : CONFIG_UAC_SPK_TASK_CORE);
    ESP_RETURN_ON_FALSE(ret_val == pdPASS, ESP_FAIL, TAG, "Failed to create usb_spk task");
#endif

    ESP_LOGI(TAG, "UAC Device Start, Version: %d.%d.%d", USB_DEVICE_UAC_VER_MAJOR, USB_DEVICE_UAC_VER_MINOR, USB_DEVICE_UAC_VER_PATCH);
    return ESP_OK;
}

esp_err_t uac_device_set_volume_percent(uint32_t volume)
{
    ESP_RETURN_ON_FALSE(s_uac_device != NULL, ESP_ERR_INVALID_STATE, TAG, "uac device not initialized");
    if (volume > 100) {
        volume = 100;
    }

    const int16_t uac_volume = volume_percent_to_uac_db(volume);
    UAC_ENTER_CRITICAL();
#if ENABLE_MUSE_LMS
    if (!have_volume || s_uac_device->volume[0] != uac_volume) pending_controls |= 1;
    have_volume = true;
#endif
    for (uint8_t channel = 0; channel <= CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX; channel++) {
        s_uac_device->volume[channel] = uac_volume;
    }
    UAC_EXIT_CRITICAL();

    return ESP_OK;
}

esp_err_t uac_device_set_mute_state(bool mute)
{
    ESP_RETURN_ON_FALSE(s_uac_device != NULL, ESP_ERR_INVALID_STATE, TAG, "uac device not initialized");

    UAC_ENTER_CRITICAL();
#if ENABLE_MUSE_LMS
    if (s_uac_device->mute[0] != (mute ? 1 : 0)) pending_controls |= 2;
#endif
    for (uint8_t channel = 0; channel <= CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX; channel++) {
        s_uac_device->mute[channel] = mute ? 1 : 0;
    }
    UAC_EXIT_CRITICAL();

    return ESP_OK;
}

esp_err_t uac_device_send_hid_consumer_control(uint16_t usage)
{
#if CFG_TUD_HID
    ESP_RETURN_ON_FALSE(s_uac_device != NULL, ESP_ERR_INVALID_STATE, TAG, "uac device not initialized");
    ESP_RETURN_ON_FALSE(tud_mounted(), ESP_ERR_INVALID_STATE, TAG, "usb not mounted");

    for (uint8_t attempt = 0; attempt < 8 && !tud_hid_ready(); attempt++) {
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    ESP_RETURN_ON_FALSE(tud_hid_ready(), ESP_ERR_TIMEOUT, TAG, "hid not ready");

    const uint16_t key = usage;
    ESP_RETURN_ON_FALSE(tud_hid_report(HID_REPORT_ID_CONSUMER_CONTROL, &key, sizeof(key)),
                        ESP_FAIL, TAG, "hid press failed");

    for (uint8_t attempt = 0; attempt < 8 && !tud_hid_ready(); attempt++) {
        vTaskDelay(pdMS_TO_TICKS(2));
    }
    if (tud_hid_ready()) {
        const uint16_t release = 0;
        (void)tud_hid_report(HID_REPORT_ID_CONSUMER_CONTROL, &release, sizeof(release));
    }

    return ESP_OK;
#else
    (void)usage;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

esp_err_t uac_device_debug_cdc_write(const uint8_t *data, size_t len, size_t *written)
{
    if (written) {
        *written = 0;
    }
#if CFG_TUD_CDC
    ESP_RETURN_ON_FALSE(s_uac_device != NULL, ESP_ERR_INVALID_STATE, TAG, "uac device not initialized");
    ESP_RETURN_ON_FALSE(data != NULL && len > 0, ESP_ERR_INVALID_ARG, TAG, "invalid cdc write");
    ESP_RETURN_ON_FALSE(tud_mounted() && tud_cdc_connected(), ESP_ERR_INVALID_STATE, TAG, "cdc not connected");

#if ENABLE_MUSE_LMS
    const size_t count = enqueue_cdc(data, len);
#else
    uint32_t available = tud_cdc_write_available();
    if (available == 0) {
        return ESP_ERR_TIMEOUT;
    }
    if (len > available) {
        len = available;
    }

    const uint32_t count = tud_cdc_write(data, (uint32_t)len);
    tud_cdc_write_flush();
#endif
    if (written) {
        *written = count;
    }
    return count > 0 ? ESP_OK : ESP_ERR_TIMEOUT;
#else
    (void)data;
    (void)len;
    return ESP_ERR_NOT_SUPPORTED;
#endif
}

bool uac_device_debug_cdc_connected(void)
{
#if CFG_TUD_CDC
    return s_uac_device != NULL && tud_mounted() && tud_cdc_connected();
#else
    return false;
#endif
}

#if CFG_TUD_CDC
static TaskHandle_t s_cdc_bootloader_restart_task = NULL;
static char s_cdc_debug_cmd[64];
static size_t s_cdc_debug_cmd_len = 0;

__attribute__((weak)) void muse_usb_debug_command(const char *command)
{
    (void)command;
}

static void cdc_bootloader_shutdown_handler(void)
{
#if CONFIG_IDF_TARGET_ESP32S3
    chip_usb_set_persist_flags(USBDC_PERSIST_ENA);
    REG_WRITE(RTC_CNTL_OPTION1_REG, RTC_CNTL_FORCE_DOWNLOAD_BOOT);
#endif
}

static void cdc_bootloader_restart_task(void *arg)
{
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(150));
    esp_register_shutdown_handler(cdc_bootloader_shutdown_handler);
    esp_restart();
    s_cdc_bootloader_restart_task = NULL;
    vTaskDelete(NULL);
}

static void schedule_cdc_bootloader_restart(void)
{
    if (s_cdc_bootloader_restart_task != NULL) {
        return;
    }
#if !ENABLE_MUSE_LMS
    tud_cdc_write_str("Rebooting to ESP32-S3 bootloader\r\n");
    tud_cdc_write_flush();
#endif
    xTaskCreate(cdc_bootloader_restart_task, "cdc_bootloader", 2048, NULL,
                tskIDLE_PRIORITY + 1, &s_cdc_bootloader_restart_task);
}

static bool cdc_debug_command_is_bootloader(const char *command)
{
    char normalized[sizeof(s_cdc_debug_cmd)];
    size_t start = 0;
    size_t end = strlen(command);
    while (start < end && isspace((unsigned char)command[start])) {
        start++;
    }
    while (end > start && isspace((unsigned char)command[end - 1])) {
        end--;
    }

    size_t out = 0;
    for (size_t i = start; i < end && out < sizeof(normalized) - 1; i++) {
        const char c = command[i];
        normalized[out++] = (char)(c == '_' || c == '-' ? ' ' : (char)tolower((unsigned char)c));
    }
    normalized[out] = '\0';

    return strcmp(normalized, "bootloader") == 0 ||
           strcmp(normalized, "reboot bootloader") == 0 ||
           strcmp(normalized, "reset bootloader") == 0 ||
           strcmp(normalized, "enter bootloader") == 0;
}

void uac_device_debug_cdc_console_byte(uint8_t byte)
{
    if (byte == '\r' || byte == '\n') {
        if (s_cdc_debug_cmd_len > 0) {
            s_cdc_debug_cmd[s_cdc_debug_cmd_len] = '\0';
            if (cdc_debug_command_is_bootloader(s_cdc_debug_cmd)) {
                schedule_cdc_bootloader_restart();
            } else {
                muse_usb_debug_command(s_cdc_debug_cmd);
            }
            s_cdc_debug_cmd_len = 0;
        }
        return;
    }

    if (byte == 0x08 || byte == 0x7f) {
        if (s_cdc_debug_cmd_len > 0) {
            s_cdc_debug_cmd_len--;
        }
        return;
    }

    if (byte >= 0x20 && byte < 0x7f && s_cdc_debug_cmd_len < sizeof(s_cdc_debug_cmd) - 1) {
        s_cdc_debug_cmd[s_cdc_debug_cmd_len++] = (char)byte;
    }
}

__attribute__((weak)) void muse_usb_cdc_receive(uint8_t byte)
{
    uac_device_debug_cdc_console_byte(byte);
}

void tud_cdc_line_coding_cb(uint8_t itf, cdc_line_coding_t const *p_line_coding)
{
    (void)itf;
    if (p_line_coding && p_line_coding->bit_rate == 1200) {
        schedule_cdc_bootloader_restart();
    }
}

void tud_cdc_rx_cb(uint8_t itf)
{
    (void)itf;
    uint8_t buf[64];
    while (tud_cdc_available()) {
        const uint32_t count = tud_cdc_read(buf, sizeof(buf));
        for (uint32_t i = 0; i < count; i++) {
            muse_usb_cdc_receive(buf[i]);
        }
    }
}
#endif
