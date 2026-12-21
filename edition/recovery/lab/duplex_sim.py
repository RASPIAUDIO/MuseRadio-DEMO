"""Sendspin duplex on an emulated S3. Run under unshare -Urn, in an empty directory.
Usage: duplex_sim.py LAB WEB BUILD SEED [usb|mic|mic-usb|assist|assist-usb|combo|pair-usb|wake-pause|settings|alarm] with aiosendspin and esp-emu installed.
Uses only synthetic audio and throwaway pairing. No physical radio is accessed.
"""
import os, threading, asyncio, http.client, json, math, struct, subprocess, sys, time
from pathlib import Path
from contextlib import ExitStack
from layout import APP, FS, T, SEL, SIZE, FF, install, sha256
from aiosendspin.audio.format import AudioFormat
from aiosendspin.noise.keys import Identity
from aiosendspin.noise.pairing import PairMethod, PairingAttempt
from aiosendspin.noise.pairing_token import decode_psk_token
from aiosendspin.noise.trust_store import InMemoryServerPairingStore
from aiosendspin.server.server import SendspinServer

if sys.argv[1]=='--pc':
    # The co-sim fixtures normally run at 9 s. Start them relative to
    # enumeration instead, after the physical consent and pairing steps.
    import runpy
    tools=Path(sys.argv[2])/'esp-emu-src/tools'
    sys.path.insert(0,str(tools))
    from cosim_tcp.devices.usb_host import UsbHost
    def delayed(task):
        def host(self,interface,endpoint):
            start=self.bus.now+50_000_000
            gen=task(self,interface,endpoint)
            req=next(gen)
            while True:
                req['at']+=start-9_000_000_000
                result=yield req
                try:req=gen.send(result)
                except StopIteration:
                    yield self.control(0x01,11,0,interface['number'])
                    return
        return host
    def cdc(self,interface,inn):
        from cosim_tcp.devices.usb_host import Stall
        # Probe the same board ID as the USB configurator during playback.
        yield self.control(0x21,0x20,0,interface-1,data=struct.pack('<IBBB',115200,0,0,8))
        yield self.control(0x21,0x22,3,interface-1)
        frame=b'IMPROV'+bytes([1,3,5,0x80,3,ord('I'),1,0])
        yield dict(endpoint=0x02,data=b'\n'+frame+bytes([sum(frame)&255]),
                   at=self.bus.now+650_000_000,timeout_us=500_000)
        data=b''
        for _ in range(12):
            try:
                _,buf,_=yield dict(endpoint=inn['addr'],length=64,timeout_us=200_000)
            except Stall:continue
            data+=buf
            if b'IMPROV'+bytes([1,0x84,10,1,0,4])+b'muse-s3' in data:
                print('PASS CDC muse-s3',flush=True)
                if pairing_test:
                    yield from pairing(self,inn)
                return
        raise AssertionError('No USB serial profile')
    def pairing(self,inn):
        import base64
        def rpc(cmd,ident,body=b''):
            print('CDC request',ident,cmd,flush=True)
            payload=bytes([0x80,3+len(body),ord(cmd),ident,0])+body
            frame=b'IMPROV'+bytes([1,3,len(payload)])+payload
            yield dict(endpoint=0x02,data=b'\n'+frame+bytes([sum(frame)&255]),timeout_us=300000)
            buf=b''
            result=b''
            for _ in range(120):
                _,part,_=yield dict(endpoint=inn['addr'],length=64,timeout_us=3000000)
                print('received',len(part),flush=True)
                buf+=part
                while (start:=buf.find(b'IMPROV\x01\x84'))>=0 and len(buf)>=start+9:
                    n=buf[start+8]
                    if len(buf)<start+n+10:break
                    packet=buf[start:start+10+n]
                    buf=buf[start+10+n:]
                    assert sum(packet[:-1])&255==packet[-1] and packet[9:11]==bytes((ident,0))
                    kind=packet[11]
                    if kind==1:result+=packet[12:-1]
                    elif kind in (0,2):return result
                    else:raise AssertionError('Unexpected USB settings response')
            raise AssertionError('USB request timed out')
        def post(i,action):
            body=b'action='+action
            yield from rpc('B',i,bytes([1,1,len(body),0])+b'/api/homeassistant')
            yield from rpc('W',i,body)
            response=yield from rpc('R',i)
            assert b' 200 ' in response.split(b'\r\n')[0]
            return json.loads(response.split(b'\r\n\r\n',1)[1])
        first=yield from post(2,b'pair')
        again=yield from post(3,b'pair')
        assert len(base64.b64decode(first['key']))==32 and first==again
        assert (yield from post(4,b'off'))=={}
        new=yield from post(5,b'pair')
        assert new!=first
        if os.getenv('MUSE_TEST_WAKE'):
            body=b'word=2&action=3&stop=2'
            yield from rpc('B',6,bytes([1,1,len(body),0])+b'/api/wake')
            yield from rpc('W',6,body)
            response=yield from rpc('R',6)
            assert b' 200 ' in response.split(b'\r\n')[0]
            print('PASS USB voice settings',flush=True)
        print('PASS USB-only key provisioning, retrieval, removal and rotation',flush=True)
    UsbHost.cdc=cdc
    UsbHost.muse_tone=delayed(UsbHost.muse_tone)
    UsbHost.muse_mic=delayed(UsbHost.muse_mic)
    pairing_test='--pairing' in sys.argv
    sys.argv=[str(tools/'cosim-tcp.py'),'5604','usb-host','--cdc-bytes','1']
    if not pairing_test:sys.argv.extend(['--muse-tone','--muse-mic','mic.wav'])
    runpy.run_path(sys.argv[0],run_name='__main__')
    sys.exit()

lab, web, build, seed=map(Path,sys.argv[1:5])
kind=sys.argv[5]
assert kind in ('usb','mic','mic-usb','assist','assist-usb','combo','pair-usb','wake-pause','settings','alarm')
voice=kind in ('assist','assist-usb')
if voice or kind=='combo':import assist_sim
usb=kind in ('usb','combo')
host=kind!='mic'
emu=lab/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu'
tools=lab/'esp-emu-src/tools'
sys.path.insert(0,str(tools/'cosim_tcp'))
import wire

def make_image():
    image=bytearray(FF*SIZE)
    player=(build/'firmware.bin').read_bytes()
    assert any(b'2.0-squeezelite-b%d\0'%n in player for n in range(28,43)) and b'Live sources' in player
    assert player[12:14]==b'\x09\0' and sha256(player[:-32]).digest()==player[-32:]
    assert sha256((build/'partitions.bin').read_bytes()).hexdigest()=='72939a5b7e10eaffda4d6696090afdd161999256f465556107cdbc30e400d1ff'
    assert b'Lab FM' in seed.read_bytes() and seed.stat().st_size==917504
    for addr,path in [(0,web/'bootloader.bin'),(T,build/'partitions.bin'),(SEL,web/'boot_app0.bin'),(FS,seed)]:
        install(image,addr,path.read_bytes())
    install(image,APP,player)
    if voice or kind=='combo':assist_sim.provision(image)
    Path('emu.bin').write_bytes(image)

def api(path='/api/system',body=None):
    c=http.client.HTTPConnection('10.89.0.2',80,timeout=25 if kind=="alarm" else 8)
    try:
        c.request('POST' if body is not None else 'GET',path,body,
                  {'X-Muse-Settings':'1','Content-Type':'application/x-www-form-urlencoded'})
        res=c.getresponse()
        data=res.read()
        if res.status!=200:raise ValueError(res.status)
        return json.loads(data)
    finally:c.close()

async def waitfor(f,limit=35):
    start=time.monotonic()
    while time.monotonic()-start<limit:
        if f():return
        await asyncio.sleep(.2)
    raise TimeoutError(str(f))

def child(args,log):
    def stop(p):
        if p.poll() is None:
            p.terminate()
            try:p.wait(4)
            except subprocess.TimeoutExpired:p.kill();p.wait()
    p=subprocess.Popen(list(map(str,args)),stdout=stack.enter_context(open(log,'wb')),stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
    stack.callback(stop,p)
    return p

sim_ms=0
def read_clock():
    global sim_ms
    while True:
        try:topic,payload=wire.recv(button)
        except OSError:return  # ExitStack closed the co-sim socket
        if not topic:return
        if topic=='SIM/CLOCK':sim_ms=wire.decode(payload).get(1,0)//1000000
def clock():
    return sim_ms

async def press(mv,ms):
    def adc(value,when):
        raw=wire.field(1,wire.varint(1))+wire.field(2,wire.varint(value))
        wire.send(button,wire.field(1,wire.varint(when*1000000))+wire.ld(13,raw))
    now=clock()
    adc(mv,now+50);adc(3200,now+50+ms)
    await waitfor(lambda:clock()>now+ms+650)

async def select_action(index):
    # B39+ uses Settings -> Actions for Sendspin (0) and HA (1..4).
    async def turn(ticks):
        at=clock()+100
        for tick in range(ticks):
            for i,pin in enumerate((7,6,7,6)):
                wire.send(button,wire.gpio_drive((at+230*tick+3*(i+1))*1000000,pin,int(i>=2)))
        await waitfor(lambda:clock()>at+230*ticks+430)
    await press(728,1550)
    assert (await asyncio.to_thread(api))['display']['menu']
    await turn(9)
    await press(1830,220)
    if index: await turn(index)
    await press(1830,220)

async def run():
    from aiosendspin.server.roles.source.v1 import SourceV1Role
    from aiosendspin.server.roles.source.stream import SourceStream
    ha=None
    chunks=[]
    orig=SourceStream._push
    def observe(self,pcm,timestamp_us):
        chunks.append((pcm,timestamp_us))
        orig(self,pcm,timestamp_us)
    SourceStream._push=observe
    class GuestClock:
        def now_us(self):
            return sim_ms*1000
    server=SendspinServer(asyncio.get_running_loop(),Identity.generate(),'Muse duplex lab',
        pairing_store=InMemoryServerPairingStore(),allow_noncompliant_clients=False,clock=GuestClock())
    await server.start_server(host='10.89.0.1',discover_clients=False)
    try:
        await waitfor(lambda:clock()>8500,60)
        for _ in range(10):
            try:
                status=await asyncio.to_thread(api)
                if status.get('sendspin',{}).get('running'):break
            except (OSError,ValueError):pass
            await asyncio.sleep(1)
        print('boot',status['firmware'],status['duplex'])
        assert status['duplex']['source']=='off'
        if kind=='combo':ha=await assist_sim.attach()
        try:await asyncio.to_thread(api,'/api/sendspin','duplex=microphone')
        except ValueError as e:assert e.args[0]==403
        else:raise AssertionError('remote mic enabled')
        info=await asyncio.to_thread(api,'/api/sendspin/token','')
        t=decode_psk_token(info['token'])
        await asyncio.wait_for(server.connect_to_client_and_wait('ws://10.89.0.2:8928/sendspin',
            for_playback=True,pairing_attempt=PairingAttempt(PairMethod.PAIRING_PSK,pairing_psk=t.pairing_psk,client_id=t.client_id)),25)
        await waitfor(lambda:(client:=server.get_client(t.client_id)) and client.is_connected and client.is_paired,20)
        c=server.get_client(t.client_id)
        print('paired',c.is_paired,c.negotiated_role_ids)
        if kind=='wake-pause':
            from aiosendspin.models.types import MediaCommand
            controller=c.role('controller@v1')
            assert controller is not None
            group=controller._group_role
            commands=[]
            original=type(group).handle_command
            def handle(self,cmd):
                commands.append(cmd.command)
                return original(self,cmd)
            type(group).handle_command=handle
            group.set_supported_commands([MediaCommand.PAUSE])
            await asyncio.to_thread(api,'/api/wake','word=1&action=3&stop=2')
            at=clock()
            wire.send(button,wire.gpio_drive(0,48,0))
            await waitfor(lambda:clock()>at+3300,45)
            wire.send(button,wire.gpio_drive(0,48,1))
            await waitfor(lambda:clock()>at+4100)
            assert (await asyncio.to_thread(api))['ha']['detecting']
            stream=c.group.start_stream()
            packet=b''.join(struct.pack('<hh',s,s) for s in (round(1200*math.sin(math.pi*i/20)) for i in range(4800)))
            fmt=AudioFormat(48000,16,2)
            for i in range(85):
                stream.prepare_audio(packet,fmt)
                await asyncio.wait_for(stream.commit_audio(),8)
                await asyncio.sleep(.035)
                if i==22:
                    assert (await asyncio.to_thread(api))['audio']['source']=='sendspin'
                    Path('speak').touch()
                if commands:break
            await waitfor(lambda:commands,20)
            c.group.stop_stream()
            print('Observed commands',commands)
            assert commands==[MediaCommand.PAUSE]
            print('PASS local Stop delivered PAUSE to Sendspin')
            return
        src=c.role('source@v1')
        assert c.is_paired and isinstance(src,SourceV1Role)
        await waitfor(lambda:src.can_start)
        src.request_start()
        await asyncio.sleep(2)
        assert not chunks and not src.stream_active
        src.request_stop()
        print('PASS no transmission before physical consent')
        print('before buttons',(await asyncio.to_thread(api))['duplex'])
        # B39 moved Share out of the hold gesture and into Settings.
        if int(status['firmware'].rsplit('-b',1)[1])>=39:
            await select_action(0)
        else:
            await press(728,2600)
        state=(await asyncio.to_thread(api))['duplex']
        print('CHECK hold',state)
        assert state['source']=='select'
        await press(1450 if usb else 1830,220)
        state=(await asyncio.to_thread(api))['duplex']
        print('input',state)
        assert state['source']==('usb' if usb else 'microphone')
        src.request_start()
        await waitfor(lambda:src.stream_active)
        print('capture started')
        if host:
            child([sys.executable,__file__,'--pc',lab],'pc.log')
        if kind=='mic-usb':
            await waitfor(lambda:Path('pc.log').exists() and b'muse mic: packet 500' in Path('pc.log').read_bytes(),45)
        await waitfor(lambda:len(chunks)>=6,45)
        def verify(begin):
            data=b''.join(p for p,t in chunks[begin:])
            samples=struct.unpack('<'+'h'*(len(data)//2),data)[::2]
            hz=44100*sum(a<=0<b for a,b in zip(samples,samples[1:]))/len(samples)
            print('input',len(samples),'frames, peak',max(samples),'frequency',round(hz),'Hz')
            assert max(samples)>128 and abs(hz-(1000 if usb else 440))<70
        verify(0)
        stream=c.group.start_stream()
        packet=b''.join(struct.pack('<hh',s,s) for s in (round(12000*math.sin(2*math.pi*1200*i/48000)) for i in range(4800)))
        fmt=AudioFormat(48000,16,2)
        both=False
        for i in range(26):
            stream.prepare_audio(packet,fmt)
            await asyncio.wait_for(stream.commit_audio(),8)
            await asyncio.sleep(.035)
            if i==20:
                state=await asyncio.to_thread(api)
                print('duplex',state['audio']['source'],state['duplex'])
                if state['audio']['source']=='sendspin' and state['duplex']['streaming']:
                    n=len(chunks)
                    await waitfor(lambda:len(chunks)>n+6,10)
                    verify(n)
                    both=True
        start=clock()
        await waitfor(lambda:clock()>start+1400,40)
        audio=(await asyncio.to_thread(api))['audio']
        print('active',audio)
        assert audio['source']=='sendspin' and audio['short_writes']==0
        c.group.stop_stream()
        assert both
        if usb:await asyncio.to_thread(api,'/api/sendspin','duplex=off')
        else:await press(728,210)
        await waitfor(lambda:not src.stream_active)
        state=(await asyncio.to_thread(api))['duplex']
        print('web stop' if usb else 'physical stop',state)
        assert state['source']=='off' and not state['streaming']
        assert c.is_connected and not state['drops']
        n=len(chunks)
        src.request_start()
        await asyncio.sleep(1.2)
        assert not src.stream_active and n==len(chunks)
        src.request_stop()
        print('PASS source stays off after remote retry')
        print('PASS', 'USB' if usb else 'mic duplex','on emulated ESP32-S3')
    finally:
        if ha:
            assert (await asyncio.to_thread(api))['ha']['connected']
            await ha.disconnect()
        await server.close()

if __name__=='__main__':
    if kind=='alarm':
        import socket,datetime
        if (os.stat('/proc/self/ns/net').st_ino==int(os.environ['BEFORE_NET'])
                or {name for _,name in socket.if_nameindex()}!={'lo'}):
            raise RuntimeError('The alarm fixture needs an isolated network namespace')
    make_image()
    for step in ['link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up']:
        subprocess.run(['ip',*step.split()],check=True)
    with ExitStack() as stack:
        if kind=='alarm':
            # DNS + SNTP are confined to the synthetic lab network.
            subprocess.run(['ip','route','add','local','default','dev','lo'],check=True)
            def listen(port):
                server=socket.socket(socket.AF_INET,socket.SOCK_DGRAM)
                server.setsockopt(socket.SOL_IP,8,1)  # Linux IP_PKTINFO
                server.bind(('0.0.0.0',port))
                while True:
                    data,anc,_,peer=server.recvmsg(1024,128)
                    addr=anc[0][2][-4:]
                    if port==53:
                        q=data[12:data.index(b'\0',12)+5]
                        ans=b'\xc0\x0c\x00\x01\x00\x01'+struct.pack('!IH',60,4)+socket.inet_aton('10.89.0.1')
                        response=data[:2]+bytes.fromhex('8180')+struct.pack('!HHHH',1,1,0,0)+q+ans
                        server.sendmsg([response],[(socket.SOL_IP,8,bytes(4)+addr+bytes(4))],0,peer)
                    else:
                        t=datetime.datetime(2026,12,20,5,59,39,tzinfo=datetime.timezone.utc)
                        ntp=struct.pack('!II',int(t.timestamp()+2208988800),0)
                        response=bytes([0x24,1,6,0xec])+bytes(8)+b'LOCL'+ntp+data[40:48]+ntp+ntp
                        server.sendto(response,peer)
            for port in [53,123]:threading.Thread(target=listen,args=(port,),daemon=True).start()
        child([emu,'--chip','esp32s3','--firmware','emu.bin','--psram-size','8M','--i2c-dev','0:0x10','--net','tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk','--wifi-fw-ap-password','museradio','--cosim-tcp','127.0.0.1:5604','--control-tcp','127.0.0.1:5609','--batch-size','30000','--timeout','260s'],'board.log')
        button=stack.enter_context(wire.connect(5604))
        claims=[wire.ld(5,wire.field(1,wire.varint(1)))]
        if kind=='wake-pause':claims.append(wire.gpio_claim(1<<48))
        if voice:claims.append(wire.gpio_claim((1<<45)|(1<<48)))
        claims.append(wire.gpio_claim((1<<6)|(1<<7)))
        wire.send(button,wire.register('panel',*claims))
        for pin in (6,7): wire.send(button,wire.gpio_drive(0,pin,1))
        if kind=='wake-pause':wire.send(button,wire.gpio_drive(0,48,1))
        if voice:
            wire.send(button,wire.gpio_drive(0,45,1))
            wire.send(button,wire.gpio_drive(0,48,1))
        threading.Thread(target=read_clock,daemon=True).start()
        codec=[tools/'cosim-tcp.py']
        if (voice or kind=='wake-pause') and os.getenv('MUSE_TEST_WAKE'):
            codec=[Path(__file__).with_name('wake_codec.py'),tools]
        child([sys.executable,*codec,'5604','i2s','--dout','17','--din','4','--wav','played.wav','--wav-by-rate'],'sound.log')
        if kind=='alarm':
            async def test_alarm():
                await waitfor(lambda:clock()>11000,100)
                d=api()['display']
                print(d,flush=True)
                for i in range(10):
                    if 'Waiting' not in d['time']: break
                    await asyncio.sleep(.8)
                    d=api()['display']
                assert 'Waiting' not in d['time']
                new=d['choices'][:9]+[1,7,0,0,99,19,1,0,1,1]
                api('/api/display','&'.join(f's{j}={v}' for j,v in enumerate(new)))
                for _ in range(60):
                    await asyncio.sleep(2)
                    d=api()['display']
                    print(d['time'],d['alarm'],d['gain'],d['chimeFrames'],flush=True)
                    if d['alarm']=='Chime' and d['chimeFrames']>100000:
                        await press(1455,220)
                        assert api()['display']['alarm']=='Snoozed'
                        await press(383,220)
                        assert api()['display']['alarm']=='Idle'
                        print('PASS synthetic NTP and ADC alarm controls')
                        return
                raise AssertionError('Alarm did not start')
            asyncio.run(test_alarm())
            sys.exit()
        if kind=='settings':
            async def check_menu():
                await waitfor(lambda:clock()>11000,75)
                status=await asyncio.to_thread(api)
                assert status['firmware'] in ('2.0-squeezelite-b35','2.0-squeezelite-b36')
                old=status['display']['choices']
                def form(values):
                    return '&'.join(f's{j}={v}' for j,v in enumerate(values))
                async def reject(values,code):
                    try:await asyncio.to_thread(api,'/api/display',form(values))
                    except ValueError as ex:assert ex.args[0]==code
                    else:raise AssertionError('unexpected write')
                await reject([99]+old[1:],400)
                await press(728,5400)
                assert (await asyncio.to_thread(api))['display']['menu']
                await reject(old,409)
                await press(1830,220) # button 2: Connections
                await press(728,220)
                assert not (await asyncio.to_thread(api))['display']['menu']
                new=[1,2,3,2,1,1,0,2,1]
                await asyncio.to_thread(api,'/api/display',form(new))
                d=(await asyncio.to_thread(api))['display']
                assert d['choices']==new+old[9:] and 850<d['remaining']<=900,d
                if status['firmware'].endswith('b36'):
                    assert len(old)==19
                    settings=new+[1,23,59,1,3,18,4,0,1,1]
                    await reject(settings[:10]+[24]+settings[11:],400)
                    await asyncio.to_thread(api,'/api/display',form(settings))
                    current=(await asyncio.to_thread(api))['display']
                    assert current['choices']==settings and current['alarm']=='Idle',current
                    await asyncio.to_thread(api,'/api/display',form(new))
                    assert (await asyncio.to_thread(api))['display']['choices']==settings
                    print('PASS alarm, VU, fade, old web client and invalid hour')
                await asyncio.to_thread(api,'/api/display',form(old))
                assert (await asyncio.to_thread(api))['display']['choices']==old
                print('PASS 5 s CHECK, menu, exit, write lock, bounds, clock, theme, source, sleep, restore')
            asyncio.run(check_menu())
            sys.exit()
        if kind=='pair-usb':
            async def setup():
                await waitfor(lambda:clock()>10000,65)
                child([sys.executable,__file__,'--pc',lab,'--pairing'],'pc.log')
                await waitfor(lambda:Path('pc.log').exists() and b'PASS USB-only' in Path('pc.log').read_bytes(),25)
                print('PASS USB configuration via CDC')
            asyncio.run(setup())
            sys.exit()
        if voice:
            pc=lambda:child([sys.executable,__file__,'--pc',lab],'pc.log')
            asyncio.run(assist_sim.run(wire,button,clock,waitfor,press,api,pc if kind=='assist-usb' else None,select_action))
        else:asyncio.run(run())
    if kind=="wake-pause" or (voice and os.getenv("MUSE_TEST_WAKE")):sys.exit()
    # Read the emulated DAC after esp-emu has flushed the wave files.
    import wave
    def check_tone(filename,hz):
        with wave.open(str(filename),'rb') as w:
            rate=w.getframerate()
            width=w.getsampwidth()
            length=rate//10
            hits=0
            while len(buf:=w.readframes(length))==length*width*w.getnchannels():
                samples=struct.unpack('<'+{2:'h',4:'i'}[width]*(len(buf)//width),buf)[::w.getnchannels()]
                freq=10*sum(a<=0<b for a,b in zip(samples,samples[1:]))
                hits+=max(samples)>128 and abs(freq-hz)<40
            print(filename,hz,'Hz for',hits*100,'ms')
            assert hits>=3
    if kind=='assist-usb':
        with wave.open('played-44100-2-32.wav','rb') as w:
            tones=[]
            while len(buf:=w.readframes(4410))==4410*8:
                samples=struct.unpack('<8820i',buf)[::2]
                freq=10*sum(a<=0<b for a,b in zip(samples,samples[1:]))
                tones.append(freq if max(samples)>128 else 0)
        print('USB before / voice / USB after',tones)
        if os.getenv("MUSE_TEST_SATELLITE"):
            import cmath
            with wave.open('played-44100-2-32.wav','rb') as w:
                windows=[]
                refs=[[cmath.exp(-2j*math.pi*f*x/44100) for x in range(4410)] for f in (830,1000)]
                while len(buf:=w.readframes(4410))==4410*8:
                    samples=struct.unpack('<8820i',buf)[::2]
                    windows.append([abs(sum(x*y for x,y in zip(samples,r))) for r in refs])
            high=max(a for a,b in windows)
            speech=[i for i,(a,b) in enumerate(windows) if a>high*.85]
            assert len(speech)>=5
            before=max(b for a,b in windows[:speech[0]])
            after=max(b for a,b in windows[speech[-1]+1:])
            ratio=sum(windows[i][1] for i in speech)/len(speech)/before
            print('Mix gain during / restored',ratio,after/before)
            assert .075<ratio<.125 and .95<after/before<1.05
            check_tone('mic.wav',440)
            assert b'PASS CDC muse-s3' in Path('pc.log').read_bytes()
            print('PASS 20 dB duck, return, USB microphone and CDC during announcement')
            sys.exit()
        during=[i for i,f in enumerate(tones) if abs(f-830)<35]
        assert len(during)>=3
        assert sum(abs(f-1000)<35 for f in tones[:during[0]])>=3
        assert sum(abs(f-1000)<35 for f in tones[during[-1]+1:])>=3
        assert b'PASS CDC muse-s3' in Path('pc.log').read_bytes()
        check_tone('mic.wav',440)
        print('PASS audible USB resume after Assist with USB mic and settings')
        sys.exit()
    if kind=='assist':
        recorded=max(Path('.').glob('played-*-2-32.wav'),key=lambda p:p.stat().st_size)
        check_tone(recorded,830)
        if Path('ha-core.log').exists():check_tone(recorded,660)
        sys.exit()
    check_tone('played-48000-2-32.wav',1200)
    if host:
        check_tone('mic.wav',440)
        assert b'PASS CDC muse-s3' in Path('pc.log').read_bytes()
        print('PASS USB configurator identity')
