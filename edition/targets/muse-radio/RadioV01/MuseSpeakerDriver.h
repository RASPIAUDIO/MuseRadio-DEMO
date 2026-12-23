#pragma once
// Included once by RadioV01.ino, after pin definitions and atomic settings I/O.
#ifndef MUSE_SPEAKER_HOST
#include "driver/ledc.h"
#include "esp_rom_gpio.h"
#include "soc/gpio_sig_map.h"
#endif
#include <atomic>
#include <mutex>

namespace MuseSpeaker {
static_assert(PA==GPIO_NUM_46);
static constexpr auto speed=LEDC_LOW_SPEED_MODE;
static constexpr auto timer=LEDC_TIMER_3;
static constexpr auto path="/spkmode";
static std::mutex lock;
static std::atomic<int> selected{ClassD};
static std::atomic<bool> attached{false};
static bool prepared=false, requested=false, powered=false;
int mode() { return selected.load(); }
bool modulating() { return attached.load(); }

// Keep the backlight on its own Arduino channel. Preload both waveforms
// before routing either one. A failed setup leaves the last route intact.
static bool prepare() {
  if (prepared) return true;
  ledc_timer_config_t cfg{};
  cfg.speed_mode=speed;
  cfg.timer_num=timer;
  cfg.duty_resolution=LEDC_TIMER_7_BIT;
  cfg.freq_hz=carrier;
  cfg.clk_cfg=LEDC_USE_XTAL_CLK;
  if (ledc_timer_config(&cfg)!=ESP_OK || ledc_get_freq(speed,timer)!=carrier) return false;
  for (auto channel:{LEDC_CHANNEL_6,LEDC_CHANNEL_7}) {
    const int value=channel==LEDC_CHANNEL_6 ? ClassAB : ClassDLimit;
    if (ledc_bind_channel_timer(speed,channel,timer)!=ESP_OK ||
        ledc_set_duty(speed,channel,duty(value))!=ESP_OK ||
        ledc_update_duty(speed,channel)!=ESP_OK) return false;
  }
  prepared=true;
  return true;
}

static void direct(bool on) {
  // Latch the desired level BEFORE detaching PWM. A GPIO write on its own
  // would leave the amplifier active during mute or headphone playback.
  gpio_set_level(PA,on);
  if (attached.exchange(false))
    esp_rom_gpio_connect_out_signal(PA,SIG_GPIO_OUT_IDX,false,false);
  powered=on;
}
static void route() {
  if (!requested || !gpio_get_level(JACK_DETECT)) { direct(false); return; }
  const int value=mode();
  if (value==ClassD || !prepared) { direct(true); return; }
  if (!powered && value==ClassAB) {
    // HT8691 table 3: enter D for 1–10 ms before requesting AB from off.
    direct(true);
    delayMicroseconds(startupMs*1000);
    if (!gpio_get_level(JACK_DETECT)) { direct(false); return; }
  }
  esp_rom_gpio_connect_out_signal(PA,value==ClassAB ? LEDC_LS_SIG_OUT6_IDX :
                                   LEDC_LS_SIG_OUT7_IDX,false,false);
  powered=true;
  attached.store(true);
}
void power(bool enable) {
  std::lock_guard<std::mutex> guard(lock);
  if (requested==enable && powered==(enable && gpio_get_level(JACK_DETECT)==1)) return;
  requested=enable;
  route();
}
void begin() {
  std::lock_guard<std::mutex> guard(lock);
  int value=normalize(loadStoredInt(path,ClassD,ClassAB,ClassDLimit));
  if (value!=ClassD && !prepare()) value=ClassD;
  selected.store(value);
  route();
}
bool save(int value) {
  if (!valid(value)) return false;
  std::lock_guard<std::mutex> guard(lock);
  if (value!=ClassD && !prepare()) return false;
  if (value!=mode() && !saveStoredInt(path,value)) return false;
  selected.store(value);
  route();
  return true;
}
} // namespace MuseSpeaker
