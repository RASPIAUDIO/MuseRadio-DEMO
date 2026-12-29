"""B41–B65 integrated bench. Run under unshare -Urn, in an empty directory.
Usage: b41_sim.py LAB WEB BUILD SEED [seconds] [--jarvis | --jarvis-phrase FILE [--wake-pause]]
The optional phrase is synthetic mono PCM at 16 kHz, signed 16-bit little-endian.
Needs esp-emu, aioesphomeapi, esp-idf-nvs-partition-gen, ffmpeg and aiosendspin.
No access to a physical radio or a real HA instance. Generates synthetic audio.
"""
from pathlib import Path
import asyncio, json, socket, struct, subprocess, sys, time, threading
import http.client, os, plistlib
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import assist_sim
from layout import APP, FS, T, SEL, SIZE, FF, BL, install, digest, sha256
from aiosendspin.noise.keys import Identity
from aiosendspin.noise.pairing import PairMethod, PairingAttempt
from aiosendspin.noise.pairing_token import decode_psk_token
from aiosendspin.noise.trust_store import InMemoryServerPairingStore
from aiosendspin.server.server import SendspinServer

LAB, WEB, BUILD, SEED=(Path(s).resolve() for s in sys.argv[1:5])
duration=int(sys.argv[5]) if len(sys.argv)>5 and not sys.argv[5].startswith('--') else 90
volume_test = '--lms-volume' in sys.argv
server_level = None
knob_writes = []
phrase=None
if '--jarvis-phrase' in sys.argv[5:]:
    phrase=Path(sys.argv[sys.argv.index('--jarvis-phrase')+1]).resolve(strict=True)
    assert 0<phrase.stat().st_size<=320000 and phrase.stat().st_size%2==0
jarvis=phrase is not None or '--jarvis' in sys.argv[5:]
pause_cue='--wake-pause' in sys.argv[5:]
if pause_cue and not phrase:
    raise SystemExit('--wake-pause requires --jarvis-phrase FILE')
host,radio='10.89.0.1','10.89.0.2'
starts=ends=sent=covers=queries=0
peers=[]
ready=threading.Event()

LAST_BUILD=65
def releases_from(first):
    return tuple(f'2.0-squeezelite-b{n}' for n in range(first,LAST_BUILD+1))

def image(*, local_action=False):
    assert __debug__ and not list(Path.cwd().iterdir())
    player=(BUILD/'firmware.bin').read_bytes()
    seed=SEED.read_bytes()
    assert len(seed)==917504 and all(s in seed for s in (b'Lab FM',b'10.89.0.1:9000/lab.mp3',b'myssid'))
    assert any(b'2.0-squeezelite-b%d\0'%n in player for n in range(41,LAST_BUILD+1))
    assert sha256(player[:-32]).digest()==player[-32:]
    assert digest((WEB/'bootloader.bin').read_bytes())==BL
    assert digest((BUILD/'partitions.bin').read_bytes())=='72939a5b7e10eaffda4d6696090afdd161999256f465556107cdbc30e400d1ff'
    raw=bytearray(FF*SIZE)
    for at,data in ((0,(WEB/'bootloader.bin').read_bytes()),(T,(BUILD/'partitions.bin').read_bytes()),
                    (SEL,(WEB/'boot_app0.bin').read_bytes()),(FS,seed),(APP,player)):
        install(raw,at,data)
    assist_sim.provision(raw,jarvis=jarvis,local_action=local_action)
    Path('emu.bin').write_bytes(raw)

def api(path='/api/system',data=None):
    c=http.client.HTTPConnection(radio,80,timeout=10)
    try:
        c.request('GET' if data is None else 'POST',path,data,{'X-Muse-Settings':'1',
                  'Content-Type':'application/x-www-form-urlencoded'})
        res=c.getresponse()
        out=res.read()
        assert res.status==200,(path,res.status)
        return json.loads(out) if path.startswith('/api') else out
    finally:
        c.close()

def receiver_info(protocol):
    # Both /info response buffers are in PSRAM on the B42 player.
    with socket.create_connection((radio,7000),timeout=10) as sock:
        sock.sendall(f'GET /info {protocol}\r\nHost: {radio}\r\nCSeq: 1\r\n\r\n'.encode())
        with sock.makefile('rb') as f:
            status=f.readline()
            assert status.startswith(protocol.encode()+b' 200 '),status
            headers=http.client.parse_headers(f)
            size=int(headers['Content-Length'])
            assert 0<size<=4096
            body=f.read(size)
            assert len(body)==size and body.startswith(b'bplist')==(protocol=='RTSP/1.0')
            return plistlib.loads(body)

class Handler(BaseHTTPRequestHandler):
    def log_message(self,*a): pass
    def reply(self,mime,payload):
        self.send_response(200)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(payload)))
        self.end_headers()
        self.wfile.write(payload)
    def do_GET(self):
        global covers,starts,ends,sent
        if self.path.startswith('/music/'):
            covers+=1
            # Fail both current and fallback on the first attempt.
            if covers<=2: self.send_error(404)
            else: self.reply('image/jpeg',jpeg)
        elif self.path.startswith('/lab.mp3') or self.path.startswith('/lms.mp3'):
            live=self.path.startswith('/lab')
            self.send_response(200)
            self.send_header('Content-Type','audio/mpeg')
            if not live: self.send_header('Content-Length',str(len(mp3)*15))
            self.end_headers()
            if live: starts+=1
            try:
                for _ in range(10000 if live else 15):
                    for i in range(0,len(mp3),2048):
                        self.wfile.write(mp3[i:i+2048])
                        if live: sent+=1
                        time.sleep(.025)
            except OSError: pass
            finally:
                if live: ends+=1
        else: self.send_error(404)
    def do_POST(self):
        global queries
        data=json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        if data['params'][1][0]=='status': queries+=1
        if data['params'][1][:2]==['mixer','volume']:
            knob_writes.append(int(data['params'][1][2]))
        result={'current_title':'Lab FM','remote':1,'duration':0,'playlist_loop':[
            {'title':'Grüße aus München','remote_title':'Lab FM','artist':'Die Ärzte','coverid':'badc0ffe'}]}
        if server_level is not None:
            result['mixer volume'] = server_level
        self.reply('application/json',json.dumps({'result':result,'id':1}).encode())

def discover():
    with socket.socket(socket.AF_INET,socket.SOCK_DGRAM) as udp:
        udp.bind(('',3483))
        while True:
            data,addr=udp.recvfrom(1024)
            if data.startswith(b'eJSON'): udp.sendto(b'EJSON\x049000CLIP\x049090',addr)

def slim():
    with socket.create_server((host,3483)) as tcp:
        while True:
            c,_=tcp.accept()
            with c:
                if c.recv(4)!=b'HELO': continue
                peers.append(c)
                ready.set()
                try:
                    while c.recv(4096): pass
                except OSError: pass
                ready.clear()

def send(packet):
    peers[-1].sendall(struct.pack('>H',len(packet))+packet)

async def wait(test,limit=45):
    end=time.monotonic()+limit
    s={}
    while time.monotonic()<end:
        try:
            s=await asyncio.to_thread(api)
            if test(s): return s
        except OSError: pass
        await asyncio.sleep(.6)
    raise AssertionError((s.get('audio'),s.get('lms'),starts,ends,sent,covers,queries))

async def exercise_volume(local):
    """Report a real applied codec level, not just an accepted JSON setting."""
    global server_level
    def mixer(level, variable=True):
        db = -74 + 37*level/25 if level < 25 else 37*(level-100)/75
        step = 256 if db >= -30 else 1
        gain = round(65536 * 10**(db/20) / step)*step if level else 0
        send(b'audg'+struct.pack('>IIBBII',0,0,int(variable),0,gain,gain))
    def play():
        send(b'aude\x01\x01')
        send(b'strms1m????'+bytes([16,0,0,48,0,10,0])+struct.pack('>IHI',0,9000,0)
             +b'GET /lms.mp3 HTTP/1.0\r\nHost: lab\r\n\r\n')
    async def volume(value):
        s=await wait(lambda s:s['audio']['source']=='squeezelite' and
                     s['audio']['volume']==value, 14)
        print('LMS applied',s['audio']['volume'],'paused',s['lms']['paused'])
    async def stop():
        send(b'strmq'+bytes(23))
        await wait(lambda s:s['audio']['source']=='radio' and
                   s['audio']['volume']==local and starts>ends, 20)
        print('Restored local',local)
    async def hold():
        # Sim time and wall time differ, especially during a parallel build.
        start=(await asyncio.to_thread(api))['lms']['uptime']
        await wait(lambda s:s['lms']['uptime']>=start+4, 35)
    async def knob():
        sys.path.insert(0,str(LAB/'esp-emu-src/tools/cosim_tcp'))
        import wire
        with wire.connect(5604) as c:
            wire.send(c,wire.register('vol-test',wire.gpio_claim((1<<42)|(1<<3))))
            for pin in (42,3): wire.send(c,wire.gpio_drive(0,pin,1))
            await asyncio.sleep(.5)
            for i,pin in enumerate((42,3,42,3)):
                wire.send(c,wire.gpio_drive(0,pin,int(i>=2)))
                await asyncio.sleep(.04)
            s=await wait(lambda s:knob_writes and s['audio']['volume']==knob_writes[-1], 16)
            assert 36 < s['audio']['volume'] <= 38, knob_writes
            print('PASS encoder GPIO 42/3 -> LMS mixer volume',knob_writes)
            mixer(knob_writes[-1])   # normal echo, then a different remote command
            mixer(33)
            await volume(33)
            mixer(36)
            await volume(36)
    assert 5 < local < 100
    mixer(5)
    await asyncio.sleep(.35)
    assert (await asyncio.to_thread(api))['audio']['volume']==local
    play()
    await volume(5)
    await hold()
    await stop()
    # Start above a stored 5. No knob turn until the entire slider sequence has passed.
    mixer(36)
    play()
    await volume(36)
    for target in (45,20,10,5,6,8,0,36):
        mixer(target)
        await volume(target)
    await knob()
    # A status poll containing an older slider must not override audg.
    server_level=16
    await hold()
    await volume(36)
    for v in (30,18,8,5):
        mixer(v)
        await asyncio.sleep(.05)
    send(b'strmp'+bytes(23))
    await wait(lambda s:s['lms']['paused'])
    await hold()
    await stop()
    server_level=None
    play()
    await volume(min(36,local))
    server_level=40
    await volume(40)
    mixer(45)
    await volume(45)
    await hold()
    await stop()
    mixer(100,False)
    server_level=100
    play()
    await hold()
    await volume(local)
    await stop()
    print('PASS saved level, slider, mute, pause fade, status fallback, fixed output and radio restore')

def check_paused_cue():
    # Idle TX can insert silent DMA blocks while waiting for the mic.
    # Check the emitted waveform independently of the firmware counter.
    from array import array
    import wave
    with wave.open('played-44100-2-32.wav','rb') as wav:
        assert wav.getframerate()==44100 and wav.getsampwidth()==4 and wav.getnchannels()==2
        samples=array('i',wav.readframes(wav.getnframes()))
    if sys.byteorder!='little':
        samples.byteswap()
    left=samples[::2]
    end=next(i+1 for i in reversed(range(len(left))) if left[i])
    window=left[end-4410:end]
    tone=window[next(i for i,x in enumerate(window) if x):]
    assert abs(len(tone)-round(.052*44100))<=3,len(tone)
    assert tone==samples[2*(end-len(tone))+1:2*end:2]
    assert sum(a<=0<b for a,b in zip([0]+list(tone),tone))==52
    assert max(abs(b-a) for a,b in zip(tone,tone[1:]))<320*65536
    print('PASS continuous 52 ms stereo ready tone with playback paused')

async def run():
    initial=await wait(lambda s:s['ha']['enabled'] and starts and ready.is_set(),90)
    level=initial['audio']['volume']
    print('Boot',initial['firmware'],initial['audio'],initial['lms'])
    if volume_test:
        await exercise_volume(level)
        return
    advanced=await asyncio.to_thread(api,'/advanced')
    Path('advanced.html').write_bytes(advanced)
    Path('status.json').write_text(json.dumps(initial))
    assert all(w in advanced for w in [b'ram_block',b'ram_min',b'Radio stop / resume'])
    ha=await assist_sim.attach()
    voice_events=[]
    if jarvis:
        # The Muse only enables the Assist detector after the peer subscribes.
        async def begin(*args):
            voice_events.append('start')
            return 0
        async def stop(*args):
            voice_events.append('stop')
        async def mic(*args):
            voice_events.append('audio')
        ha.subscribe_voice_assistant(handle_start=begin,handle_stop=stop,handle_audio=mic)
    server=SendspinServer(asyncio.get_running_loop(),Identity.generate(),'B41 Lab',
        pairing_store=InMemoryServerPairingStore(),allow_noncompliant_clients=False)
    try:
        await server.start_server(host=host,discover_clients=False)
        entities,_=await ha.list_entities_services()
        names={e.name:e.key for e in entities}
        assert len(names)==12 and 'Radio stop' in names and 'Radio resume' in names,names
        print('PASS 12 entities',list(names))
        info=await asyncio.to_thread(api,'/api/sendspin/token','')
        t=decode_psk_token(info['token'])
        await asyncio.wait_for(server.connect_to_client_and_wait('ws://10.89.0.2:8928/sendspin',
            for_playback=True,pairing_attempt=PairingAttempt(PairMethod.PAIRING_PSK,pairing_psk=t.pairing_psk,client_id=t.client_id)),25)
        print('PASS connected Sendspin, LMS and ESPHome')
        await asyncio.sleep(4)
        paired=await asyncio.to_thread(api)
        assert paired['ha']['connected'] and paired['lms']['connected'] and paired['airplay2_enabled']
        assert server.get_client(t.client_id).is_connected and paired['audio']['source']=='radio'
        print('Paired radio',paired['lms'])
        if jarvis:
            assert paired['ha']['word']==3 and paired['ha']['armed'] and paired['ha']['detecting']
            print('PASS Hey Jarvis armed in synthetic lab')
            if initial['firmware'] in releases_from(65):
                assert paired['ha']['wakeSound'] and paired['ha']['wakeSounds']==0
                assert b'id="wakeSound"' in advanced
                for enabled in (False, True):
                    await asyncio.to_thread(api,'/api/wake',f'sound={int(enabled)}')
                    h=(await asyncio.to_thread(api))['ha']
                    assert h['wakeSound'] is enabled and h['word']==3 and h['armed'] and h['detecting']
                print('PASS wake sound toggle with no change to microphone consent')
        if pause_cue:
            ha.button_command(names['Radio stop'])
            await wait(lambda s:s['audio']['stopped'] and ends==starts)
            assert not voice_events
            Path('speak').touch()
            await wait(lambda s:'stop' in voice_events,90)
            assert voice_events.count('start')==1 and voice_events.count('audio')>12
            ha.send_voice_assistant_event(assist_sim.V.VOICE_ASSISTANT_RUN_END,{})
            state=await wait(lambda s:s['ha']['detecting'] and not s['ha']['listening'])
            assert state['audio']['stopped'] and state['ha']['wakeSounds']==1
            assert state['ha']['wakeDrops']==state['audio']['short_writes']==0
            return
        lms_peer=peers[-1]
        smart = 'screen' in initial['display']
        if smart:
            choices=initial['display']['choices'][:]
            assert len(choices)==20 and choices[19]==0
            choices[4]=choices[19]=1
            def save(values):
                body='&'.join('s%d=%d'%(j,v) for j,v in enumerate(values))
                api('/api/display',body)
            await asyncio.to_thread(save,choices)
            await asyncio.to_thread(save,choices[:19])  # cached legacy form
            await wait(lambda s:s['display']['choices']==choices and s['display']['playing'])
        for k in range(3):
            old=starts
            ha.button_command(names['Radio stop'])
            s=await wait(lambda s:s['audio'].get('stopped') and ends==starts)
            assert s['audio']['volume']==level and not s['audio']['cover']
            ha.button_command(names['Radio stop'])
            await asyncio.sleep(2)
            assert ends==starts==old
            if smart and k==0:
                assert s['display']['screen']=='on'
                def clock(state):
                    send(b'strmt'+bytes(23))
                    return (state['display']['screen']=='clock' and state['display']['clock_drawn']
                            and not state['display']['playing'])
                await wait(clock,75)
            before=sent
            ha.button_command(names['Radio resume'])
            s=await wait(lambda s:not s['audio'].get('stopped') and sent>before+20)
            ha.button_command(names['Radio resume'])
            assert s['audio']['volume']==level and s['audio']['preset']==initial['audio']['preset']
            if smart and k==0:
                await wait(lambda s:s['display']['screen']=='on' and s['display']['playing'])
                await asyncio.to_thread(save,initial['display']['choices'])
                print('PASS B50 HA stop, dim clock, stream resumes and wakes screen, legacy form')
            print('PASS actual radio TCP close and reconnect',k+1,starts,ends,sent)
        if initial['firmware'] in releases_from(43) and jarvis:
            assert 0 < s['ha']['wakeQueuePeak'] <= 36
            assert 0 <= s['ha']['wakeQueued'] <= 36
        if phrase:
            assert not voice_events
            # wake_codec starts feeding the synthetic phrase on the next I2S read.
            Path('speak').touch()
        send(b'aude\x01\x01')
        send(b'strms1m????'+bytes([16,0,0,48,0,10,0])+struct.pack('>IHI',0,9000,0)
             +b'GET /lms.mp3 HTTP/1.0\r\nHost: lab\r\n\r\n')
        if phrase:
            s=await wait(lambda s:s['audio']['source']=='squeezelite'
                         and s['audio']['input_rate']==44100 and 'audio' in voice_events)
            assert voice_events.count('start')==1 and s['ha']['wakeDrops']==paired['ha']['wakeDrops']==0
            if initial['firmware'] in releases_from(65):
                assert s['ha']['wakeSounds']==1
            print('PASS synthetic Hey Jarvis concurrent with LMS start')
            return
        s=await wait(lambda s:s['audio']['source']=='squeezelite' and s['audio'].get('title')=='Grüße aus München')
        assert not s['audio']['cover_sent']
        print('PASS title before JPEG retry',s['lms']['ram'])
        s=await wait(lambda s:s['audio']['source']=='squeezelite' and s['audio'].get('cover_sent'),75)
        print('LMS audio',s['audio'],s['lms'])
        assert s['audio']['title']=='Grüße aus München' and s['audio']['artist']=='Die Ärzte' and covers>=3 and queries>=2
        ha.button_command(names['Radio stop'])
        await asyncio.sleep(1)
        assert (await asyncio.to_thread(api))['audio']['source']=='squeezelite'
        send(b'strmq'+bytes(23))
        await wait(lambda s:s['audio']['source']=='radio' and not s['audio']['stopped'] and starts>ends)
        print('PASS LMS German text, artwork sent to TFT, foreign stop ignored and back to radio')
        values=[]
        start=time.monotonic()
        old=starts
        previous=sent
        while True:
            s=await asyncio.to_thread(api)
            m=s['lms']
            assert s['ha']['connected'], ('ESPHome disconnected',m['uptime'])
            assert s['airplay2_enabled'], ('AirPlay disabled',m['uptime'])
            assert m['connected'] and ready.is_set() and peers[-1] is lms_peer, ('LMS reconnect',m['uptime'])
            # Real LMS polls status. A silent fake peer hits SlimProto's 35 s
            # inactivity timeout and can reconnect between two RAM samples.
            send(b'strmt'+bytes(23))
            assert server.get_client(t.client_id).is_connected
            assert s['audio']['source']=='radio' and starts==old and starts>ends
            row=[m[k] for k in ('uptime','ram','ram_block','ram_min','ram_outside_pct','psram')]
            assert 0<row[2]<=row[1] and 0<=row[4]<=100 and row[3]<=row[1]
            values.append(row)
            print('SAMPLE',*row,sent)
            if time.monotonic()-start>=duration: break
            await asyncio.sleep(3)
        assert sent>previous and len(values)>1 and values[-1][0]>values[0][0]
        assert all(s['audio'][k]==0 for k in ('short_writes','buffer_events','radio_missing_buffers'))
        assert s['audio']['output_rate']==44100 and s['audio']['volume']==level
        print('End of soak',s['audio'],s['lms'])
        if jarvis:
            assert s['ha']['armed'] and s['ha']['detecting']
            assert not voice_events, 'Unexpected voice traffic'
            if initial['firmware'] in releases_from(65):
                assert s['ha']['wakeSounds']==0
            if initial['firmware'] in releases_from(42):
                assert s['ha']['wakeDrops']==paired['ha']['wakeDrops']==0, 'Lost wake frames during LMS handoff'
            print('PASS no voice traffic, wake queue drops',s['ha']['wakeDrops'])
        print('PASS same LMS connection through soak')
        print('PASS soak, free range',min(v[1] for v in values),max(v[1] for v in values))
        xml=await asyncio.to_thread(receiver_info,'HTTP/1.1')
        binary=await asyncio.to_thread(receiver_info,'RTSP/1.0')
        assert all(xml[key] and xml[key]==binary[key] for key in ('name','deviceid','model'))
        print('PASS AirPlay HTTP and RTSP receiver info')
        if initial['firmware'] in releases_from(44):
            assert all(s['sendspin'][key]==0 for key in (
                'diagLosses','diagSlewBlocks','diagForwardJumps','diagWriteGaps','diagMaxWriteMs','diagMaxJumpMs'))
            print('PASS Sendspin counters stay clean across other sources')
        print('Memory in bytes: paired, steady floor, low watermark, smallest largest block, PSRAM floor',
              paired['lms']['ram'],*(min(v[j] for v in values) for j in (1,3,2,5)))
        if initial['firmware'] in releases_from(42):
            assert paired['lms']['ram']>=65000 and min(v[1] for v in values)>=65000
    finally:
        await ha.disconnect()
        await server.close()

if __name__=='__main__':
    assert [name for _, name in socket.if_nameindex()]==['lo']
    image()
    for arg in ('link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up'):
        subprocess.run(['ip',*arg.split()],check=True)
    ff=['ffmpeg','-loglevel','error','-f','lavfi','-i']
    mp3=subprocess.check_output(ff+['sine=frequency=440:duration=5','-ac','2','-b:a','128k','-write_xing','0','-id3v2_version','0','-f','mp3','-'])
    jpeg=subprocess.check_output(ff+['testsrc2=size=150x150','-frames:v','1','-c:v','mjpeg','-f','image2pipe','-'])
    station=ThreadingHTTPServer((host,9000),Handler)
    for job in [station.serve_forever,discover,slim]:threading.Thread(target=job,daemon=True).start()
    cmd=[LAB/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu','--chip','esp32s3',
         '--firmware','emu.bin','--psram-size','8M','--i2c-dev','0:0x10','--net',
         'tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk',
         '--wifi-fw-ap-password','museradio','--cosim-tcp','127.0.0.1:5604',
         '--batch-size','30000','--timeout',str(360+duration)+'s']
    with open('board.log','xb') as log:
        proc=subprocess.Popen(cmd,stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
        try:
            if phrase:
                tools=LAB/'esp-emu-src/tools'
                codec=[sys.executable,Path(__file__).with_name('wake_codec.py'),tools,
                       '5604','i2s','--dout','17','--din','4','--wav','played.wav','--wav-by-rate']
                time.sleep(.6)  # let the emulator start its co-simulation listener
                with open('sound.log','xb') as sound:
                    cp=subprocess.Popen(codec,env={**os.environ,'MUSE_TEST_WAKE':str(phrase)},
                        stdout=sound,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
                    try:
                        asyncio.run(run())
                    finally:
                        cp.terminate()
                        cp.wait(timeout=10)
            else:
                asyncio.run(run())
        finally:
            proc.terminate()
            proc.wait(timeout=10)
    log=Path('board.log').read_bytes()
    assert log.count(b'Boot reset_reason=')==1 and b'Guru Meditation' not in log
    print('PASS single boot')
    if pause_cue:
        check_paused_cue()
