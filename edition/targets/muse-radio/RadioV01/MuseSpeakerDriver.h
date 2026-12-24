#pragma once
// Included once by RadioV01.ino, after pin definitions and atomic settings I/O.
#ifndef MUSE_SPEAKER_HOST
#pragma push_macro("version")
#undef version
#include "driver/mcpwm_prelude.h"
#include "esp_rom_gpio.h"
#include "esp_timer.h"
#include "soc/gpio_sig_map.h"
#include "soc/gpio_struct.h"
#pragma pop_macro("version")
#endif
#include <atomic>
#include <mutex>

namespace MuseSpeaker {
static_assert(PA==GPIO_NUM_46);
static constexpr auto path="/spkmode";
static std::mutex lock;
static std::atomic<int> selected{ClassD};
static std::atomic<bool> attached{false}, quiet{false}, fault{false};
static bool requested=false;
enum class Phase { Off, Shutdown, Wake, Playing, Failed };
static Phase phase=Phase::Off;
static int64_t due=0, highSince=0;
static unsigned retries=0;
static void advance(void*);

int mode() { return selected.load(); }
bool modulating() { return attached.load(); }
bool settling() { return quiet.load(); }
bool failed() { return fault.load(); }

#ifndef MUSE_SPEAKER_HOST
// Only the two experimental requests allocate an MCPWM channel. The IDF
// generator initially owns PA, so allocate it with the amplifier shut down.
static esp_timer_handle_t deadline=nullptr;
static mcpwm_timer_handle_t timer=nullptr;
static mcpwm_oper_handle_t oper=nullptr;
static mcpwm_cmpr_handle_t cmp=nullptr;
static mcpwm_gen_handle_t gen=nullptr;
static int pwmSignal=-1;
static bool running=false;

static bool makeTimer() {
  if (deadline) return true;
  esp_timer_create_args_t t{};
  t.callback=advance;
  t.name="speaker-start";
  return esp_timer_create(&t,&deadline)==ESP_OK;
}
static void cancelTimer() { if (deadline) esp_timer_stop(deadline); }
static bool armTimer(int64_t us) {
  return esp_timer_start_once(deadline,us)==ESP_OK;
}
static bool prepare(int value) {
  if (!running) {
    mcpwm_timer_config_t t{};
    t.group_id=0;
    t.clk_src=MCPWM_TIMER_CLK_SRC_PLL160M;
    t.resolution_hz=160000000;
    t.count_mode=MCPWM_TIMER_COUNT_MODE_UP;
    t.period_ticks=32;
    t.flags.update_period_on_empty=1;
    mcpwm_operator_config_t o{};
    o.group_id=0;
    mcpwm_comparator_config_t c{};
    c.flags.update_cmp_on_tez=1;
    mcpwm_generator_config_t g{};
    g.gen_gpio_num=PA;
    mcpwm_gen_timer_event_action_t up{};
    up.direction=MCPWM_TIMER_DIRECTION_UP;
    up.event=MCPWM_TIMER_EVENT_EMPTY;
    up.action=MCPWM_GEN_ACTION_HIGH;
    mcpwm_gen_compare_event_action_t down{};
    down.direction=MCPWM_TIMER_DIRECTION_UP;
    down.action=MCPWM_GEN_ACTION_LOW;
    bool ok=mcpwm_new_timer(&t,&timer)==ESP_OK &&
            mcpwm_new_operator(&o,&oper)==ESP_OK &&
            mcpwm_operator_connect_timer(oper,timer)==ESP_OK &&
            mcpwm_new_comparator(oper,&c,&cmp)==ESP_OK &&
            mcpwm_new_generator(oper,&g,&gen)==ESP_OK;
    if (ok) pwmSignal=GPIO.func_out_sel_cfg[PA].func_sel;
    gpio_set_level(PA,0);
    esp_rom_gpio_connect_out_signal(PA,SIG_GPIO_OUT_IDX,false,false);
    down.comparator=cmp;
    ok=ok && pwmSignal>=0 && pwmSignal!=SIG_GPIO_OUT_IDX &&
       mcpwm_generator_set_action_on_timer_event(gen,up)==ESP_OK &&
       mcpwm_generator_set_action_on_compare_event(gen,down)==ESP_OK &&
       mcpwm_comparator_set_compare_value(cmp,2)==ESP_OK &&
       mcpwm_timer_enable(timer)==ESP_OK;
    if (ok && mcpwm_timer_start_stop(timer,MCPWM_TIMER_START_NO_STOP)!=ESP_OK) {
      mcpwm_timer_disable(timer);
      ok=false;
    }
    if (!ok) {
      if (gen) mcpwm_del_generator(gen);
      if (cmp) mcpwm_del_comparator(cmp);
      if (oper) mcpwm_del_operator(oper);
      if (timer) mcpwm_del_timer(timer);
      gen=nullptr;cmp=nullptr;oper=nullptr;timer=nullptr;
      return false;
    }
    running=true;
  }
  // Update on timer zero while disconnected. Neither request uses LEDC.
  if (mcpwm_timer_set_period(timer,32)!=ESP_OK) return false;
  delayMicroseconds(5);
  if (mcpwm_comparator_set_compare_value(cmp,highTicks(value))!=ESP_OK) return false;
  delayMicroseconds(5);
  if (mcpwm_timer_set_period(timer,periodTicks(value))!=ESP_OK) return false;
  delayMicroseconds(5);
  return true;
}
#endif

static void direct(bool on) {
  gpio_set_level(PA,on);
  if (attached.exchange(false))
    esp_rom_gpio_connect_out_signal(PA,SIG_GPIO_OUT_IDX,false,false);
}
static bool allowed() { return requested && gpio_get_level(JACK_DETECT)==1; }
static void off(bool error=false) {
  cancelTimer();
  direct(false);
  phase=error?Phase::Failed:Phase::Off;
  fault.store(error);
  quiet.store(false);
}
static void schedule(Phase next, int64_t us) {
  phase=next;
  due=esp_timer_get_time()+us;
  if (!armTimer(us)) off(true);
}
static void route() {
  if (!allowed()) { off(); return; }
  cancelTimer();
  fault.store(false);
  retries=0;
  if (mode()==ClassD) {
    direct(true);
    phase=Phase::Playing;
    quiet.store(false);
    return;
  }
  quiet.store(true);
  direct(false);
  if (!makeTimer() || !prepare(mode())) { off(true); return; }
  schedule(Phase::Shutdown,shutdownUs);
}

// No sleeps in the USB, web, audio or timer tasks. Mute or jack insertion
// cancels a pending wake. A queued callback can never override a later route.
static void advance(void*) {
  std::unique_lock<std::mutex> guard(lock,std::try_to_lock);
  if (!guard.owns_lock()) {
    // A replacement timer may already be armed by route().
    armTimer(500);
    return;
  }
  if (phase!=Phase::Shutdown && phase!=Phase::Wake) return;
  if (!allowed()) { off(); return; }
  const int64_t now=esp_timer_get_time();
  if (now<due) { armTimer(due-now); return; } // already armed if a stale callback
  if (phase==Phase::Shutdown) {
    direct(true);
    highSince=esp_timer_get_time();
    schedule(Phase::Wake,wakeUs(mode()));
    return;
  }
  if (mode()==ClassAB && now-highSince>10000) {
    direct(false);
    if (++retries>2) { off(true); return; }
    schedule(Phase::Shutdown,shutdownUs);
    return;
  }
  esp_rom_gpio_connect_out_signal(PA,pwmSignal,false,false);
  attached.store(true);
  if (!allowed()) { off(); return; }
  if (mode()==ClassAB && esp_timer_get_time()-highSince>10000) {
    direct(false);
    if (++retries>2) { off(true); return; }
    schedule(Phase::Shutdown,shutdownUs);
    return;
  }
  phase=Phase::Playing;
  quiet.store(false);
}
void power(bool enable) {
  std::lock_guard<std::mutex> guard(lock);
  requested=enable;
  if (!allowed()) { off(); return; }
  if (phase==Phase::Off) route();
}
void begin() {
  std::lock_guard<std::mutex> guard(lock);
  selected.store(normalize(loadStoredInt(path,ClassD,ClassAB,ClassDLimit)));
  route();
}
// Publish the last change from any transport. Only the UI loop draws it.
static std::atomic<int> noticeRequest{-1};
int takeNotice() { return noticeRequest.exchange(-1); }
bool save(int value) {
  if (!valid(value)) return false;
  std::lock_guard<std::mutex> guard(lock);
  if (value==mode() && !failed()) return true;
  if (value!=ClassD && !makeTimer()) return false;
  const bool changed=value!=mode();
  if (changed && !saveStoredInt(path,value)) return false;
  selected.store(value);
  route();
  const bool ok=!failed();
  if (changed) noticeRequest.store(ok ? value : -1);
  return ok;
}
} // namespace MuseSpeaker
