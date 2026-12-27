"""Run with the isolated HA 2026.12 test environment in the emulator's network namespace."""
import asyncio,os,tempfile
from pathlib import Path
from homeassistant import bootstrap,runner
from homeassistant.setup import async_setup_component

async def add_audio(hass):
    # Synthetic STT and TTS isolate the device transport and the HA pipeline
    # from cloud costs, language packs and physical microphones.
    import io, math, struct, wave
    from homeassistant.components import stt, tts
    from homeassistant.components.assist_pipeline.pipeline import async_update_pipeline,async_get_pipeline
    class Speech(stt.SpeechToTextEntity):
        _attr_name='Lab recognition'
        entity_id='stt.lab'
        supported_languages=['en','en-US']
        supported_formats=list(stt.AudioFormats)
        supported_codecs=list(stt.AudioCodecs)
        supported_bit_rates=list(stt.AudioBitRates)
        supported_sample_rates=list(stt.AudioSampleRates)
        supported_channels=list(stt.AudioChannels)
        async def async_process_audio_stream(self,metadata,stream):
            total=0
            async for block in stream:
                total+=len(block)
                if total>=8000:break
            print('HA STT bytes',total,flush=True)
            assert total>=8000
            return stt.SpeechResult('What time is it?',stt.SpeechResultState.SUCCESS)
    class Answer(tts.TextToSpeechEntity):
        _attr_name='Lab reply'
        entity_id='tts.lab'
        _attr_supported_languages=['en','en-US']
        _attr_default_language='en'
        async def async_get_tts_audio(self,message,language,options=None):
            print('HA TTS reply',message[:80],flush=True)
            data=io.BytesIO()
            with wave.open(data,'wb') as w:
                w.setparams((1,2,16000,0,'NONE','NONE'))
                w.writeframes(b''.join(struct.pack('<h',round(10000*math.sin(2*math.pi*660*k/16000))) for k in range(16000)))
            return 'wav',data.getvalue()
    await hass.data[stt.DATA_COMPONENT].async_add_entities([Speech()])
    await hass.data[tts.DATA_COMPONENT].async_add_entities([Answer()])
    await async_update_pipeline(hass,async_get_pipeline(hass),language='en',stt_engine='stt.lab',
                                stt_language='en',tts_engine='tts.lab',tts_language='en')
    print('lab pipeline',async_get_pipeline(hass).stt_engine,flush=True)

async def main(td):
    Path(td,'configuration.yaml').write_text('''homeassistant:
  name: Muse Lab
  country: FR
  time_zone: Europe/Paris
  unit_system: metric
  currency: EUR
  latitude: 48
  longitude: 2
  elevation: 0
http:
  server_host: 127.0.0.1
''')

    hass=await bootstrap.async_setup_hass(runner.RuntimeConfig(td,skip_pip=True,log_no_color=True))
    assert hass
    await hass.async_start()
    try:
        ok=await async_setup_component(hass,'esphome',{})
        print('HA ESPHome',ok)
        assert ok
        await add_audio(hass)
        if not os.getenv('LAB_KEY'):return
        flow=hass.config_entries.flow
        res=await flow.async_init('esphome',context={'source':'user'},data={'host':'10.89.0.2','port':6053})
        print('user',res['type'],res.get('step_id'),res.get('errors'))
        assert res.get('step_id')=='encryption_key'
        res=await flow.async_configure(res['flow_id'],{'noise_psk':os.environ['LAB_KEY']})
        print('pair',res['type'],res.get('step_id'),res.get('errors'))
        assert res['type']=='create_entry'
        if os.getenv('LAB_LUXE'):
            for _ in range(90):
                if hass.states.async_entity_ids('assist_satellite'):
                    print('PASS Home Assistant Luxe satellite',flush=True)
                    await asyncio.sleep(240)
                    return
                await asyncio.sleep(.5)
            raise RuntimeError('Missing Assist satellite')
        # Only the disposable lab instance grants the radio permission.
        entry=res['result']
        hass.config_entries.async_update_entry(entry, options={**entry.options,'allow_service_calls':True})
        for i in range(60):
            await asyncio.sleep(.5)
            ids=[e for e in hass.states.async_entity_ids() if '.muse_radio_' in e]
            if any(e.startswith('assist_satellite.') for e in ids) and sum(e.startswith('text.') for e in ids)==6:break
        print('HA entities',sorted(ids))
        assert sum(e.startswith('event.') for e in ids)==4
        assert sum(e.startswith('text.') for e in ids)==6
        assert any(e.endswith('_display_message') for e in ids)
        assert any(e.startswith('assist_satellite.') for e in ids)
        actions=[]
        async def play(call):
            actions.append(call.data)
        hass.services.async_register('media_player','play_media',play)
        await hass.services.async_call('text','set_value',
            {'entity_id':'text.muse_radio_station_2','value':'library://radio/567'},blocking=True)
        for _ in range(50):
            if hass.states.get('text.muse_radio_station_2').state=='library://radio/567':break
            await asyncio.sleep(.2)
        else:raise AssertionError('Station assignment not acknowledged')
        print('PASS Home Assistant setup and satellite',flush=True)
        if os.getenv('PANEL'):
            for _ in range(120):
                for e in ids:
                    if e.startswith('event.') and hass.states.get(e).attributes.get('event_type')=='hold':
                        for _ in range(25):
                            if actions:break
                            await asyncio.sleep(.2)
                        assert len(actions)==1 and actions[0]['media_content_id']=='library://radio/567'
                        assert actions[0]['entity_id']=='media_player.muse_lab'
                        print('PASS HA station service dispatch to test player',flush=True)
                        print('PASS automation trigger',e,flush=True)
                        await asyncio.sleep(16)
                        return
                await asyncio.sleep(.2)
            raise AssertionError('No HA event')
    finally:
        await hass.async_stop()
if __name__=='__main__':
    with tempfile.TemporaryDirectory() as td:
        asyncio.run(main(td))
