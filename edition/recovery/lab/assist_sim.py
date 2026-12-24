"""HA native API test against a real ESP32-S3 binary, in the duplex_sim namespace.
Requires aioesphomeapi + esp-idf-nvs-partition-gen. No user key or real microphone.
"""
import asyncio, base64, math, os, struct, subprocess, sys
from pathlib import Path
from aioesphomeapi import APIClient
from aioesphomeapi.model import VoiceAssistantEventType as V, Event, TextState

def provision(image, *, jarvis=False, local_action=False):
    global key
    key=os.urandom(32)
    wake='wake,data,u32,65537\n' if os.getenv('MUSE_TEST_VERIFY') else ''
    if jarvis:
        # Lab NVS only. Simulate a locally confirmed Hey Jarvis (WakePolicy.h).
        wake=f'wake,data,u32,{(1<<18) | (int(local_action)<<4) | 3}\n'
    Path('ha.csv').write_text('key,type,encoding,value\nmuse-ha,namespace,,\napi,data,hex2bin,'+key.hex()+'\n'+wake)
    subprocess.run([sys.executable,'-m','esp_idf_nvs_partition_gen','generate','ha.csv','ha.bin','0x5000'],check=True)
    data=Path('ha.bin').read_bytes()
    assert len(data)==0x5000
    image[0x9000:0xe000]=data

async def run(wire,button,clock,waitfor,press,api,pc=None,select_action=None):
    await waitfor(lambda:clock()>9000,60)
    for i in range(10):
        try:
            status=await asyncio.to_thread(api)
            break
        except OSError:await asyncio.sleep(1)
    print('boot',status['firmware'],status['ha'])
    assert status['ha']['enabled'] and not status['ha']['usb'] and 'key' not in status['ha']
    try:await asyncio.to_thread(api,'/api/homeassistant','action=pair')
    except ValueError as e:assert e.args[0]==403
    else:raise AssertionError('pairing key exposed')
    print('PASS no pairing via LAN')
    def client(k):
        return APIClient('10.89.0.2',6053,'',noise_psk=base64.b64encode(k).decode())
    bad=client(os.urandom(32))
    try:await bad.connect(login=True,log_errors=False)
    except Exception as e:print('invalid test key rejected',type(e).__name__)
    else:raise AssertionError('unpaired client')
    await asyncio.sleep(.8)
    cli=client(key)
    await cli.connect(login=True)
    try:
        info=await cli.device_info()
        print('connected',info.name, info.project_name, info.voice_assistant_feature_flags)
        assert info.voice_assistant_feature_flags==159
        entities,_=await cli.list_entities_services()
        names={e.name:e.key for e in entities}
        print('entities',list(names))
        buttons = {'Radio stop', 'Radio resume'}
        if status['firmware'] in ('2.0-squeezelite-b41','2.0-squeezelite-b42'):
            assert len(names)==12 and buttons.issubset(names)
        else:
            assert len(names)==10
        assert 'Display message' in names
        inputs=[]; calls=[]; starts=[]; audio=[]; cancels=[]
        cli.subscribe_home_assistant_states_and_services(inputs.append,calls.append,lambda *a:None)
        async def begin(*args):
            starts.append(args)
            return 0
        async def cancel(force):cancels.append(force)
        async def mic(data,*args):audio.append(data)
        verify=bool(os.getenv('MUSE_TEST_VERIFY'))
        if verify:
            config=await cli.get_voice_assistant_configuration(6)
            assert list(config.active_wake_words)==['okay_nabu']
        cli.subscribe_voice_assistant(handle_start=begin,handle_stop=cancel,handle_audio=mic,wake_word_audio=verify)
        await waitfor(lambda:len(inputs)>=6)
        cli.text_command(names['Music Assistant player'],'media_player.muse_lab')
        cli.text_command(names['Station 1'],'library://radio/123')
        await waitfor(lambda:len(inputs)>=8)
        print('text entity state updates',len(inputs),flush=True)
        # The ADC simulator powers up midrange, which looks like key 1.
        await press(3200,250)
        if int(status['firmware'].rsplit('-b',1)[1])>=39:
            await select_action(1)
        else:
            await press(1450,1250)
        print('buttons',len(inputs),'calls',len(calls),flush=True)
        await waitfor(lambda:calls and any(isinstance(v,Event) and v.event_type=='hold' for v in inputs))
        assert calls[0].service=='media_player.play_media'
        assert calls[0].data=={'entity_id':'media_player.muse_lab','media_content_type':'radio',
                              'enqueue':'replace','media_content_id':'library://radio/123'}
        assert not starts and not audio
        print('PASS HA hold event, station action and no microphone before physical request')
        if os.getenv('MUSE_TEST_WAKE'):
            async def status():
                return (await asyncio.to_thread(api))['ha']
            assert not (await status())['armed']
            for body in ('word=1&action=3&stop=0&follow=1','word=1&action=0&stop=0&follow=2','word=4&action=0&stop=1','word=1&action=-1&stop=2','word=1&action=0&stop=3'):
                try:await asyncio.to_thread(api,'/api/wake',body)
                except ValueError as ex:assert ex.args[0]==400
                else:raise AssertionError('invalid wake configuration accepted')
            follow=os.getenv("MUSE_TEST_FOLLOW","")
            chosen=int(os.getenv("MUSE_TEST_WORD","3"))
            if verify:
                h=await status()
                assert h['verify'] and h['verifyReady'] and not h['armed']
            for n in (() if verify else (2,1,3,chosen)):
                await asyncio.to_thread(api,'/api/wake',f'word={n}&action=0&stop=1')
                current=await status()
                assert current['word']==n and not current['armed'] and not current['detecting']
            if follow:
                await asyncio.to_thread(api,'/api/wake',f'word={chosen}&action=0&stop=0&follow={int(follow!="off")}')
                assert (await status())['follow']==(follow!="off")
            print('PASS config via Wi-Fi, no remote activation')
            async def volume():
                at=clock()
                wire.send(button,wire.gpio_drive(0,48,0))
                await waitfor(lambda:clock()>at+3300,50)
                wire.send(button,wire.gpio_drive(0,48,1))
                await waitfor(lambda:clock()>at+4300,30)
            test_stop=bool(os.getenv("MUSE_TEST_STOP"))
            if test_stop:
                await asyncio.to_thread(api,'/api/wake','word=1&action=3&stop=2')
                before=(await asyncio.to_thread(api))['audio']['volume']
                print('Initial volume',before)
                assert before>0
            await volume()
            current=await status()
            print('VOL',current)
            assert current['armed'] and current['detecting']
            assert not starts and not audio
            Path('speak').touch()
            if test_stop:
                at=clock()
                await waitfor(lambda:clock()>at+4900,60)
                after=await asyncio.to_thread(api)
                print('after Stop',after['ha'],after['audio']['volume'])
                assert after['audio']['volume']==0 and not audio and not starts
                print('PASS local Stop silenced radio without opening an Assist session')
                return
            await waitfor(lambda:starts or clock()>35000,65)
            print('after wake',await status(),len(starts),len(audio))
            if verify:
                await waitfor(lambda:sum(map(len,audio))>=50560,18)
                assert len(starts)==1 and starts[0][-1].audio_bytes==48000
                cli.send_voice_assistant_event(V.VOICE_ASSISTANT_WAKE_WORD_REJECTED,{})
                at=clock()
                await waitfor(lambda:clock()>at+600)
                assert not (await status())['listening']
                after=len(audio)
                await volume()
                assert after==len(audio) and not (await status())['armed']
                print("PASS local trigger, 1.5 s pre-roll, rejection closes mic and restores playback")
                return
            await waitfor(lambda:len(audio)>12 and cancels==[False],12)
            assert len(starts)==1
            if follow:
                def event(name,**data):
                    cli.send_voice_assistant_event(getattr(V,'VOICE_ASSISTANT_'+name),data)
                event('STT_END',text='Play a station')
                event('INTENT_END',speech='Which one?',conversation_id='test-turn',
                      continue_conversation='1' if follow!='end' else '0')
                event('TTS_START',text='Which one?')
                event('TTS_END',url='/unused')
                event('RUN_END')
                event('TTS_STREAM_START')
                for i in range(10):
                    cli.send_voice_assistant_audio(struct.pack('<hh',900,-900)*256)
                    await asyncio.sleep(.035)
                assert not (await status())['listening']
                event('TTS_STREAM_END')
                at=clock()
                await waitfor(lambda:clock()>at+850,20)
                h=await status()
                print('follow-up',h)
                assert h['replies']==1 and not starts[0][0]
                if follow=='yes':
                    assert h['followups']==1 and h['listening']
                    previous_packets=len(audio)
                    Path('reply').touch()
                    await waitfor(lambda:len(starts)==2 and len(cancels)==2,25)
                    assert starts[1][0]=='test-turn' and not starts[1][3]
                    if os.getenv("MUSE_TEST_QUIET_REPLY"):
                        # Only buffered turns should disable the second VAD.
                        assert not (starts[0][1] & 1 or starts[1][1] & 1)
                        data=b"".join(audio[previous_packets:])
                        pcm=[v[0] for v in struct.iter_unpack("<h",data)]
                        # Check both words actually reached Assist, not just a start event.
                        peaks=[i for i,v in enumerate(pcm) if abs(v)>35]
                        assert peaks and 9800 < peaks[-1]-peaks[0] < 13200
                        assert any(6000 < b-a < 8500 for a,b in zip(peaks,peaks[1:]))
                        assert 150 < max(map(abs, pcm)) <= 16384
                        assert len(pcm)-peaks[-1]>19200
                        print("PASS quiet reply and second syllable across 1 s gap")
                    event('INTENT_END',speech='Playing FIP',conversation_id='test-turn',continue_conversation='0')
                    event('RUN_END')
                else:
                    assert not h['followups'] and not h['listening'] and len(starts)==1
                print('PASS spoken and visual response, conversation policy',follow)
            else:
                cli.send_voice_assistant_event(V.VOICE_ASSISTANT_RUN_END,{})
            await volume()
            assert not (await status())['armed']
            print('PASS simulated VOL, local keyword, automatic endpoint and disarm. Turns',len(starts))
            return
        if os.getenv("MUSE_TEST_SATELLITE"):
            import io, wave
            from aioesphomeapi.model import VoiceAssistantTimerEventType as T
            async def current():
                return (await asyncio.to_thread(api))['ha']
            cli.text_command(names["Display message"],"Pasta is ready")
            cli.send_voice_assistant_timer_event(T(0),"one","Pasta",8,8,True)
            cli.send_voice_assistant_timer_event(T(0),"two","Tea",5,5,True)
            at=clock()
            await waitfor(lambda:clock()>at+500)
            h=await current()
            assert h["messages"]==1 and h["timers"]==2
            cli.send_voice_assistant_timer_event(T(1),"one","Pasta",8,3,False)
            cli.send_voice_assistant_timer_event(T(2),"two","Tea",5,0,False)
            at=clock()
            await waitfor(lambda:clock()>at+350)
            assert (await current())["timers"]==1
            cli.send_voice_assistant_timer_event(T(3),"one","Pasta",8,0,False)
            at=clock()
            await waitfor(lambda:clock()>at+2000)
            h=await current()
            assert not h["timers"] and h["alarms"]==1
            print("PASS HA display, two timers, pause/cancel and finish")
            buf=io.BytesIO()
            with wave.open(buf,'wb') as wav:
                wav.setparams((1,2,16000,0,'NONE',''))
                wav.writeframes(b''.join(struct.pack('<h',round(10500*math.sin(2*math.pi*830*x/16000))) for x in range(16000)))
            async def respond(reader,writer):
                await reader.readuntil(b'\r\n\r\n')
                data=buf.getvalue()
                writer.write(b'HTTP/1.1 200 OK\r\nContent-Type: audio/wav\r\nContent-Length: %d\r\nConnection: close\r\n\r\n'%len(data)+data)
                await writer.drain()
                writer.close()
            async with await asyncio.start_server(respond,'10.89.0.1',8112):
                bad=await cli.send_voice_assistant_announcement_await_response("http://127.0.0.1:8112/no",12)
                assert not bad.success
                if pc:
                    pc()
                    await waitfor(lambda:Path('pc.log').exists() and b'muse tone: packet 500' in Path('pc.log').read_bytes())
                ok=await cli.send_voice_assistant_announcement_await_response("http://10.89.0.1:8112/test.wav",18,"Test")
                assert ok.success
                if pc:
                    await waitfor(lambda:b'muse tone: complete' in Path('pc.log').read_bytes())
            h=await current()
            assert h['announcements']==h['announceErrors']==1 and not audio and not starts
            print("PASS foreign URL refused, HA WAV played to completion with no mic")
            return
        async def hold(check=True):
            at=clock()
            wire.send(button,wire.gpio_drive(0,45,0))
            await waitfor(lambda:clock()>at+1000)
            if check:
                assert (await asyncio.to_thread(api))['ha']['listening']
                assert not audio and not starts, 'audio left before release'
            await waitfor(lambda:clock()>at+1700)
            wire.send(button,wire.gpio_drive(0,45,1))
            await waitfor(lambda:clock()>at+2220)
            status=await asyncio.to_thread(api)
            print('dial',clock(),status['ha'],'starts',len(starts),'packets',len(audio))
        if pc:
            pc()
            await waitfor(lambda:Path('pc.log').exists() and b'muse tone: packet 500' in Path('pc.log').read_bytes())
            print('USB before Assist',(await asyncio.to_thread(api))['audio']['source'])
        await hold()
        await waitfor(lambda:len(audio)>12 and cancels==[False])
        assert not (await asyncio.to_thread(api))['ha']['listening']
        print('PASS PTT opened while held, no pre-release network audio, one non-abort end')
        def event(name,**data):
            cli.send_voice_assistant_event(getattr(V,'VOICE_ASSISTANT_'+name),data)
        event('STT_VAD_END')
        event('STT_END',text='Play music')
        pcm=b''.join(audio)
        samples=struct.unpack('<'+'h'*(len(pcm)//2),pcm)
        hz=16000*sum(a<=0<b for a,b in zip(samples,samples[1:]))/len(samples)
        print('mic',len(samples),round(hz),'Hz',max(samples))
        assert max(samples)>128 and abs(hz-440)<70
        event('TTS_START',text='Here is your music.')
        event('TTS_END',url='/unused')
        event('RUN_END')
        event('TTS_STREAM_START')
        for k in range(36):
            cli.send_voice_assistant_audio(b''.join(struct.pack('<h',round(10500*math.sin(2*math.pi*830*x/16000))) for x in range(512*k,512*(k+1))))
            await asyncio.sleep(.032)
        event('TTS_STREAM_END')
        at=clock()
        await waitfor(lambda:clock()>at+2000)
        after=await asyncio.to_thread(api)
        print('after voice',after['ha'],after['audio']['source'])
        if pc:
            assert not after['ha']['listening']
            await waitfor(lambda:b'muse tone: complete' in Path('pc.log').read_bytes())
            return
        assert not after['ha']['listening'] and after['audio']['source']==status['audio']['source']
        at=clock()
        wire.send(button,wire.gpio_drive(0,45,0))
        await waitfor(lambda:clock()>at+850)
        assert (await asyncio.to_thread(api))['ha']['listening']
        await press(728,220)
        wire.send(button,wire.gpio_drive(0,45,1))
        await waitfor(lambda:clock()>at+2200)
        assert not (await asyncio.to_thread(api))['ha']['listening']
        assert len(starts)==1 and cancels==[False]
        print('PASS CHECK while holding sends nothing')
        # A stuck dial cancels locally. Its eventual release must not send anything.
        at=clock()
        wire.send(button,wire.gpio_drive(0,45,0))
        await waitfor(lambda:clock()>at+1100)
        assert (await asyncio.to_thread(api))['ha']['listening']
        await waitfor(lambda:clock()>at+16400,60)
        assert not (await asyncio.to_thread(api))['ha']['listening']
        wire.send(button,wire.gpio_drive(0,45,1))
        await waitfor(lambda:clock()>at+17100)
        assert len(starts)==1 and cancels==[False]
        print('PASS stuck dial times out locally without sending')
        await hold(False)
        await waitfor(lambda:len(starts)==2 and len(cancels)==2)
        await press(728,220)
        await waitfor(lambda:cancels==[False,False,True])
        n=len(audio)
        await asyncio.sleep(.5)
        assert len(audio)==n
        print('PASS CHECK closes Assist')
        await hold(False)
        await waitfor(lambda:len(starts)==3)
    finally:
        await cli.disconnect()
    await asyncio.sleep(1)
    status=await asyncio.to_thread(api)
    assert not status['ha']['connected'] and not status['ha']['listening']
    print('PASS session disconnect')
    cli=client(key)
    await cli.connect(login=True)
    try:
        stored=[]
        cli.subscribe_states(stored.append)
        await waitfor(lambda:len(stored)>=5)
        assert any(isinstance(v,TextState) and v.state=='library://radio/123' for v in stored)
        print('PASS reconnect and station persistence')
    finally:await cli.disconnect()
    # Optional real Home Assistant Core integration on a private, routeless TAP.
    if runtime:=os.getenv('MUSE_HA_CORE_PYTHON'):
        env=dict(os.environ,LAB_KEY=base64.b64encode(key).decode(),PANEL='1')
        env.pop('PYTHONPATH',None)
        with open('ha-core.log','wb') as log:
            proc=await asyncio.create_subprocess_exec(runtime,'-u',str(Path(__file__).with_name('assist_core.py')),
                                                       env=env,stdout=log,stderr=log)
            try:
                await waitfor(lambda:proc.returncode is not None or b'PASS Home Assistant' in Path('ha-core.log').read_bytes(),60)
                assert proc.returncode is None, 'see ha-core.log'
                await press(1830,1350)
                await waitfor(lambda:b'PASS automation trigger' in Path('ha-core.log').read_bytes(),20)
                await hold(False)
                assert await asyncio.wait_for(proc.wait(),45)==0
                assert b'HA TTS reply' in Path('ha-core.log').read_bytes()
                assert b'PASS automation trigger' in Path('ha-core.log').read_bytes()
                print('PASS Home Assistant Core add device, entities, Assist satellite, HA event')
            finally:
                if proc.returncode is None:
                    proc.terminate()
                    await proc.wait()

async def attach():
    cli=APIClient('10.89.0.2',6053,'',noise_psk=base64.b64encode(key).decode())
    await cli.connect(login=True)
    info=await cli.device_info()
    assert info.voice_assistant_feature_flags==159
    seen=[]
    cli.subscribe_states(seen.append)
    for _ in range(50):
        if len(seen)>=5:break
        await asyncio.sleep(.2)
    assert len(seen)>=5
    print('PASS simultaneous encrypted HA client')
    return cli
