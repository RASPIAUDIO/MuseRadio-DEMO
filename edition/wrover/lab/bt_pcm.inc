// Compiled into the disposable, isolated TLS test image only.
// Inject at the Bluedroid PCM callback. Leave the queue, renderer, real
// network session arbitration, DSP and I2S output unchanged.
static void pcmStimulus(void*) {
  int16_t wave[480];
  for (;;) {
    const unsigned rate=format;
    if (token() && q->head.load()-q->tail.load()<12) {
      const unsigned period=rate==44100 ? 48 : 40;
      for(unsigned i=0;i<240;++i)
        wave[2*i]=wave[2*i+1]=int16_t(6000*sin(2*3.14159265*i/period));
      receive(reinterpret_cast<uint8_t*>(wave),sizeof wave);
    }
    delay(2);
  }
}
static bool simulate(const char* cmd) {
  esp_a2d_cb_param_t a{};
  if(!strcmp(cmd,"lab-end")){
    a.conn_stat.state=ESP_A2D_CONNECTION_STATE_DISCONNECTED;
    sink(ESP_A2D_CONNECTION_STATE_EVT,&a);
    return true;
  }
  if(!strcmp(cmd,"lab-pause") || !strcmp(cmd,"lab-resume")) {
    if(!link) return false;
    a.audio_stat.state=!strcmp(cmd,"lab-pause") ? ESP_A2D_AUDIO_STATE_SUSPEND : ESP_A2D_AUDIO_STATE_STARTED;
    sink(ESP_A2D_AUDIO_STATE_EVT,&a);
    return true;
  }
  bool high=!strcmp(cmd,"lab48");
  if(!high && strcmp(cmd,"lab44")) return false;
  if(!q) {
    auto* space=heap_caps_malloc(sizeof(Queue),MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT);
    if(!space) return false;
    q=new(space) Queue{};
    if(xTaskCreatePinnedToCoreWithCaps(render,"bt-pcm",6144,nullptr,5,nullptr,1,
          MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT)!=pdPASS ||
       xTaskCreatePinnedToCore(pcmStimulus,"stimulus",3072,nullptr,4,nullptr,0)!=pdPASS) return false;
  }
  link=true;
  a.audio_cfg.mcc.type=ESP_A2D_MCT_SBC;
  a.audio_cfg.mcc.cie.sbc_info.samp_freq=high?1:2;
  sink(ESP_A2D_AUDIO_CFG_EVT,&a);
  esp_avrc_ct_cb_param_t m{};
  auto text=[&](int attr,const char* value){
    m.meta_rsp.attr_id=attr;
    m.meta_rsp.attr_text=(uint8_t*)value;
    m.meta_rsp.attr_length=strlen(value);
    ct(ESP_AVRC_CT_METADATA_RSP_EVT,&m);
  };
  text(ESP_AVRC_MD_ATTR_TITLE,high?"Lab 48":"Lab 44");
  text(ESP_AVRC_MD_ATTR_ARTIST,"MnCast");
  esp_avrc_tg_cb_param_t v{};
  v.set_abs_vol.volume=32;
  tg(ESP_AVRC_TG_SET_ABSOLUTE_VOLUME_CMD_EVT,&v);
  a.audio_stat.state=ESP_A2D_AUDIO_STATE_STARTED;
  sink(ESP_A2D_AUDIO_STATE_EVT,&a);
  return true;
}
