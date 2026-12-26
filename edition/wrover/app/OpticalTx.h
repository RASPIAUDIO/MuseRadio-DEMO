#pragma once
#include "Board.h"
#if MUSE_WROVER_MNCAST
#include "Spdif.h"
#include "driver/i2s_std.h"

// Only included by Audio.cpp. The B64 player owns a single TX channel and
// serializes source handoffs. Never feed BMC words to the EQ or Multiroom.
namespace OpticalTx {
constexpr size_t wireBytes=4*sizeof(uint32_t);
constexpr size_t batch=96;
static_assert(DMA_FRAME_NUM==batch*2);
static Spdif::Encoder encoder;
static uint32_t wire[batch*4];
static bool selected, ready;
static unsigned repeat=1;

inline bool select(i2s_chan_handle_t tx,i2s_std_gpio_config_t& gpio) {
  if(gpio.dout!=Board::SPDIF) return true;
  selected=true;
  gpio.bclk=gpio.ws=GPIO_NUM_NC;
  i2s_std_slot_config_t slot=I2S_STD_MSB_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,I2S_SLOT_MODE_STEREO);
  return i2s_channel_reconfig_std_slot(tx,&slot)==ESP_OK;
}

// The decoder and timing feedback always use the source rate. Only the
// physical serializer sees a double rate, with 64 bits per wire word pair.
inline bool clock(i2s_chan_handle_t tx,i2s_std_clk_config_t cfg,uint16_t& logicalFrames) {
  ready=false;
  repeat=1;
  while(cfg.sample_rate_hz<32000 && repeat<4) {
    cfg.sample_rate_hz*=2;
    repeat*=2;
  }
  if(!encoder.reset(cfg.sample_rate_hz)) return false;
  logicalFrames=batch/repeat;
  if(cfg.sample_rate_hz>96000) cfg.mclk_multiple=I2S_MCLK_MULTIPLE_128;
  cfg.sample_rate_hz*=2;
  ready=i2s_channel_reconfig_std_clock(tx,&cfg)==ESP_OK;
  return ready;
}

// IDF fills complete DMA descriptors before waiting. A write starts and
// ends on a PCM boundary, and 1536 is divisible by 16, 32 and 64.
inline esp_err_t write(i2s_chan_handle_t tx,const int32_t* pcm,size_t bytes,
                       size_t* accepted,uint32_t timeout,bool preload=false) {
  *accepted=0;
  if(!ready || bytes%8) return ESP_ERR_INVALID_STATE;
  while(*accepted<bytes) {
    size_t chunk=(bytes-*accepted)/8;
    if(chunk>batch/repeat) chunk=batch/repeat;
    auto next=encoder;
    if(repeat==1 || !pcm) next.encode(pcm,chunk*repeat,wire);
    else for(size_t i=0;i<chunk*repeat;++i)
      next.encode(pcm+2*(i/repeat),1,wire+4*i);
    size_t requested=chunk*repeat*wireBytes, sent=0;
    esp_err_t err=preload?i2s_channel_preload_data(tx,wire,requested,&sent)
                         :i2s_channel_write(tx,wire,requested,&sent,timeout);
    if(sent%(repeat*wireBytes) || sent>requested) {
      ready=false;
      return ESP_ERR_INVALID_SIZE;
    }
    const size_t done=sent/(repeat*wireBytes);
    *accepted+=done*8;
    if(sent==requested) encoder=next;
    else encoder.advance(done*repeat);
    if(err!=ESP_OK) return err;
    if(sent!=requested) return ESP_ERR_TIMEOUT;
    if(pcm) pcm+=2*done;
  }
  return ESP_OK;
}
}  // namespace OpticalTx
#endif
