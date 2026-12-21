"""Run the Muse UAC callbacks and the player's empty-queue branch on a host."""
from pathlib import Path
import subprocess
import tempfile

root = Path(__file__).resolve().parents[2] / "targets/muse-radio"
usb = (root / "components/espressif__usb_device_uac/usb_device_uac.c").read_text(encoding="utf-8")
player = (root / "RadioV01/UsbAudioService.cpp").read_text(encoding="utf-8")


def callback(name):
    start = usb.index(name + "(")
    start = usb.rindex("\n", 0, start) + 1
    return usb[start:usb.index("\n}", start) + 2]


empty = player.index("    if (writeLen == 0) {")
decision = player[empty:player.index("      s_prebufferReady = false;", empty)]
callbacks = "\n".join(callback(name) for name in (
    "muse_usb_speaker_open", "tud_mount_cb", "tud_umount_cb", "tud_suspend_cb",
    "tud_audio_set_itf_cb", "tud_audio_set_itf_close_EP_cb",
))

code = """
#include <stdatomic.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <assert.h>
#include <inttypes.h>
#define CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_TX 1
#define CFG_TUD_AUDIO_FUNC_1_N_CHANNELS_RX 2
#define SPEAK_CHANNEL_NUM 2
#define MIC_CHANNEL_NUM 1
#define TU_LOG2(...)
#define TU_LOG1(...)
#define ESP_LOGI(...)
#define xTaskNotifyGive(x)
#define tu_u16_low(x) (x)
#define tu_le16toh(x) (x)
#define ENABLE_MUSE_LMS 1
typedef struct { uint8_t wIndex, wValue; } tusb_control_request_t;
static uint8_t spk_resolutions_per_format[]={16}, mic_resolutions_per_format[]={16};
static struct {
    atomic_bool spk_active;
    bool mic_active;
    unsigned spk_itf_num, mic_itf_num, spk_data_size, mic_data_size;
    unsigned spk_resolution, mic_resolution, spk_bytes_per_frame, mic_bytes_per_frame;
    uint32_t current_sample_rate;
    unsigned spk_bytes_per_ms, mic_bytes_per_ms, spk_frame_accum, mic_frame_accum;
} fake = { .spk_itf_num=1, .mic_itf_num=2, .current_sample_rate=44100 }, *s_uac_device;
""" + callbacks + """
static unsigned faults;
static void addUnderrun(void) { faults++; }
static void render(int writeLen) {
""" + decision + """
    }
}
int main(void) {
    tusb_control_request_t speaker={1,1}, mic={2,1}, micstop={2,0}, stop={1,0};
    assert(!muse_usb_speaker_open());
    s_uac_device = &fake;
    tud_mount_cb();
    render(0);
    assert(!faults);
    tud_audio_set_itf_cb(0, &speaker);
    render(500);
    assert(!faults);
    tud_audio_set_itf_cb(0, &mic);
    tud_audio_set_itf_close_EP_cb(0, &micstop);
    render(0);
    assert(faults==1);  // the speaker is still live
    tud_audio_set_itf_close_EP_cb(0, &stop);
    render(0);
    assert(faults==1);
    tud_audio_set_itf_cb(0, &speaker);
    render(0);
    assert(faults==2);  // a new stream can stall too
    tud_suspend_cb(false);
    render(0);
    assert(faults==2);
    tud_audio_set_itf_cb(0, &speaker);
    tud_umount_cb();
    render(0);
    assert(faults==2);
    puts("PASS active stall, data, stop, reopen, microphone close, suspend, unplug");
}
"""

with tempfile.TemporaryDirectory() as tmp:
    exe = Path(tmp) / "usb_speaker"
    subprocess.run(["cc", "-std=c11", "-Wall", "-Wextra", "-Werror", "-x", "c",
                    "-", "-o", str(exe)], input=code, text=True, check=True)
    subprocess.run([str(exe)], check=True)
