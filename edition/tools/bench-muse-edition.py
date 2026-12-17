"""Run the Muse Squeezelite image on esp-emu in an isolated TAP namespace.

Run under WSL: unshare -Urn /mnt/d/muse-s3-emulation/net-venv/bin/python -u tools/bench-muse-edition.py
"""
from pathlib import Path
import argparse, hashlib, json, os, signal, socket, struct, subprocess, threading, time, wave
import numpy as np
import http.client, sys

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT/'build/muse-s3-muse_radio_squeezelite/muse_radio_squeezelite'
HOST = '10.89.0.1'

# HELO type, SlimProto format + four parameters, ffmpeg options.
# MP4 and ADTS share a decoder but use different container flags in LMS.
FORMATS = {
    'pcm': ('pcm', None, []),
    'wav': ('wav', None, []),
    'aiff': ('aif', None, []),
    'flac': ('flc', b'f????', ['-c:a','flac']),
    'ogf': ('ogf', b'fo???', ['-c:a','flac','-f','ogg']),
    'mp3': ('mp3', b'm????', ['-c:a','libmp3lame','-b:a','192k']),
    'aac': ('aac', b'a2???', ['-c:a','aac','-b:a','160k','-f','adts']),
    'm4a': ('aac', b'a5???', ['-c:a','aac','-b:a','160k','-movflags','+faststart']),
    'alac': ('alc', b'l????', ['-c:a','alac','-movflags','+faststart','-f','ipod']),
    'opus': ('ops', b'u????', ['-c:a','libopus','-b:a','128k']),
    'ogg': ('ogg', b'o????', ['-c:a','libvorbis','-q:a','5']),
}

def fixture(folder, lab):
    raw = bytearray((BUILD/'firmware.factory.bin').read_bytes())
    assert len(raw) <= 0x800000
    raw.extend(b'\xff' * (0x800000-len(raw)))
    assert raw[0x8000:0x8c00] == (BUILD/'partitions.bin').read_bytes()
    flash = (BUILD/'firmware.bin').read_bytes()
    package = ROOT/'dist/web/SerialConfig/firmware/muse-radio-s3-squeezelite'
    version = json.loads((package/'manifest.json').read_text())['version']
    checksum = json.loads((package/'upgrade.json').read_text())['sha256']
    assert version.startswith('2.0-squeezelite-') and version.encode() in flash
    assert raw[0x400000:0x400000+len(flash)] == flash and hashlib.sha256(flash).hexdigest()==checksum
    # Synthetic station only, no credentials from a production unit.
    fs = (lab/'sta-littlefs.bin').read_bytes()
    assert len(fs)==0xe0000
    raw[0x310000:0x3f0000] = fs
    print('Application',len(flash),hashlib.sha256(flash).hexdigest())
    (folder/'flash.bin').write_bytes(raw)

def serve(sock, payload, result):
    try:
        with sock.accept()[0] as s:
            s.settimeout(60)
            req=b''
            while b'\r\n\r\n' not in req:
                data=s.recv(2048)
                if not data or len(req)>8192: raise ValueError('bad request')
                req+=data
            s.sendall(b'HTTP/1.1 200 OK\r\nContent-Type: application/octet-stream\r\nConnection: close\r\nContent-Length: '+str(len(payload)).encode()+b'\r\n\r\n'+payload)
            result.append(len(payload))
    except Exception as e:
        result.append(repr(e))

def listen(port, kind=socket.SOCK_STREAM):
    s=socket.socket(socket.AF_INET,kind)
    s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1)
    s.settimeout(75)
    s.bind(('' if kind==socket.SOCK_DGRAM else HOST, port))
    if kind==socket.SOCK_STREAM:s.listen(2)
    return s

def exact(s, n):
    body=bytearray()
    while len(body)<n:
        part=s.recv(n-len(body))
        if not part:raise EOFError((n,len(body)))
        body+=part
    return bytes(body)

def call(ip, path, body=None):
    con=http.client.HTTPConnection(ip,timeout=18)
    try:
        con.request('GET' if body is None else 'POST',path,body,
                    {'X-Muse-Settings':'1','Content-Type':'application/x-www-form-urlencoded'})
        res=con.getresponse()
        data=res.read()
        assert res.status==200,(path,res.status,data[:80])
        return json.loads(data) if path.startswith('/api/') else data
    finally:
        con.close()

def control(client,cmd):
    packet=b'strm'+cmd+bytes(23)
    client.sendall(struct.pack('>H',len(packet))+packet)

def until(client,event):
    data=b''
    deadline=time.monotonic()+22
    while event not in data:
        if time.monotonic()>deadline:raise TimeoutError(event)
        chunk=client.recv(4096)
        if not chunk:raise EOFError(event)
        data+=chunk
    return data

def probe(s, http, payload, codec, rate, depth, exercise=False):
    with s.accept()[0] as client:
        client.settimeout(30)
        header=exact(client,8)
        assert header[:4]==b'HELO',header
        data=exact(client,int.from_bytes(header[4:],'big'))
        assert b'Muse Radio' in data and b'flc' in data and b'pcm' in data, data[-180:]
        print('HELO', data[-156:])
        assert b'Depth=32' in data and b'MaxSampleRate=96000' in data
        cap, header, _ = FORMATS[codec]
        assert cap.encode() in data.split(b','), (cap, data[-180:])
        ip=client.getpeername()[0]
        if exercise:
            assert b'id="playerForm"' in call(ip,'/system')
            assert b'id="hardware"' in call(ip,'/advanced')
            status=call(ip,'/api/system')
            assert status['lms']['connected'] and status['audio']['source']!='squeezelite',status['audio']
            assert status['lms']['host']==HOST and status['lms']['http_port']==9000
            print("System + Advanced available before streaming",status['lms'])
            local = status['audio']['volume']
            def mixer(old, gain):
                msg = b'audg' + struct.pack('>IIBBII', old, old, 1, 0, gain, gain)
                client.sendall(struct.pack('>H', len(msg)) + msg)
            # Live server controls while idle must not hijack local volume.
            mixer(46, 3840)  # SqueezePlay, level 50
            time.sleep(.25)
            assert call(ip, '/api/system')['audio']['volume'] == local
        result=[]
        thread=threading.Thread(target=serve,args=(http,payload,result),daemon=True)
        thread.start()
        params = b'p'+str(depth//8-1).encode()+{44100:b'3',48000:b'4',88200:b':',96000:b'9'}[rate]
        request = b'strms1' + (header or params + (b'20' if codec == 'aiff' else b'21'))
        request+=bytes([min(255, max(8,len(payload)//2048)),0,0,48,0,10,0])+struct.pack('>IHI',0,http.getsockname()[1],0)
        request+=b'GET /tone HTTP/1.0\r\nHost: lab\r\n\r\n'
        commands = [b'aude\x01\x01']
        if not exercise:
            commands.append(b'audg'+struct.pack('>IIBBII',0,0,0,0,65536,65536))
        for packet in commands + [request]:
            client.sendall(struct.pack('>H',len(packet))+packet)
        if exercise:
            control(client,b'p')
            until(client,b'STMp')
            time.sleep(2)
            status=call(ip,'/api/system')
            print("Paused while buffering", status['lms'],status['audio'])
            assert status['lms']['paused'] and status['audio']['source']=='squeezelite'
            assert status['lms']['elapsed_ms']==0
            assert status['audio']['volume'] == min(50, local)
            for legacy, gain, level in [(0, 0, 0), (46, 3840, 50)]:
                mixer(legacy, gain)
                deadline = time.monotonic() + 6
                while call(ip, '/api/system')['audio']['volume'] != min(level, local):
                    assert time.monotonic() < deadline, 'mute/restore did not reach codec'
                    time.sleep(.15)
            control(client,b'u')
        thread.join(80)
        assert result==[len(payload)],result
        print('Sent',len(payload),'bytes')
        telemetry=call(ip,'/api/system')
        print('During stream',telemetry['audio'],telemetry['lms'])
        client.settimeout(40)
        received=b''
        deadline=time.monotonic()+70
        while time.monotonic()<deadline:
            data=client.recv(4096)
            if not data:raise ValueError('LMS connection closed during playback')
            received+=data
            if b'STMn' in received:raise ValueError('decoder failed')
            if b'STMu' in received:break
        assert b'STMs' in received and b'STMu' in received,received[-120:]
        print('LMS start/end confirmed')
        if exercise:
            status=call(ip,'/api/system')
            assert not status['lms']['paused'] and status['audio']['source']!='squeezelite',status['audio']
            print('Source after EOF',status['audio'])
            assert status['audio']['volume'] == local
            result.clear()
            threading.Thread(target=serve,args=(http,payload,result),daemon=True).start()
            client.sendall(struct.pack('>H',len(request))+request)
            until(client,b'STMs')
            print('Disconnect while playing')
    if exercise:
        s.settimeout(18)
        with s.accept()[0] as new:
            new.settimeout(12)
            hello=exact(new,8)
            assert hello[:4]==b'HELO'
            exact(new,int.from_bytes(hello[4:],'big'))
            status=call(ip,'/api/system')
            print('Reconnected',status['audio'],status['lms'])
            assert status['audio']['volume'] == local
            assert status['lms']['connected'] and status['audio']['source']!='squeezelite'
            assert call(ip,'/api/lms','enabled=1&name=Lab+Muse&server=')['ok']
            assert call(ip,'/api/system')['lms']['name']=='Lab Muse'
            print('NVS readback OK on emulated device')

def reference_peaks(path, frequency):
    # A lossy encoder can change the peak even at unity gain.
    decoded = subprocess.check_output(['ffmpeg','-v','error','-i',str(path),'-ar',str(frequency),
                                       '-ac','2','-f','s32le','-'])
    ref = np.frombuffer(decoded,dtype='<i4').reshape(-1,2).astype(float)
    return np.max(np.abs(ref[frequency*3//2:frequency*5//2]),axis=0)


def verify(path, targets, frequency, depth, exercise, seconds, peaks, codec):
    with wave.open(str(path),'rb') as f:
        print(f.getparams())
        nch,bits,rate=f.getnchannels(),f.getsampwidth(),f.getframerate()
        assert nch==2 and bits==4 and rate==frequency
        buf=np.frombuffer(f.readframes(f.getnframes()),dtype='<i'+str(bits)).reshape((-1,2))
    if codec in ('pcm', 'wav', 'aiff') and not exercise:
        # The uncompressed fixture starts with a single zero frame. An EOF
        # at a split frame can still pass both FFT and signal-count checks.
        active = np.flatnonzero(np.any(np.abs(buf.astype(np.int64)) > 8, axis=1))
        assert active.size, 'no PCM output'
        frames = int(active[-1] - active[0]) + 2
        print('PCM frames including initial zero', frames, 'expected', seconds * frequency)
        assert frames == seconds * frequency, ('wrong PCM duration', frames, seconds * frequency)
        assert np.diff(active).max() <= 2, 'unexpected silence in PCM output'
    for ch,hz in enumerate(targets):
        v=buf[:,ch].astype(float)
        idx=np.flatnonzero(abs(v)>8)
        assert len(idx)>(seconds-2)*frequency, ('insufficient signal',ch,len(idx))
        center=idx[0]+frequency*2
        clip=v[center-frequency//2:center+frequency//2]
        fft=abs(np.fft.rfft(clip*np.hanning(len(clip))))
        peak=np.argmax(fft[1:])+1
        print('FFT channel',ch+1,peak,'Hz at',frequency,'Hz')
        assert abs(peak-hz)<=3,(peak,hz)
        if exercise:
            # At 50 the ES8388 already attenuates. The I2S bus must still
            # carry the original peak, not another -24.67 dB from audg.
            ratio = np.max(np.abs(clip)) / peaks[ch]
            print('I2S peak relative to decoded reference', round(ratio, 5))
            assert 0.99 < ratio < 1.01, 'unexpected software gain'
        if depth==24:
            bins=np.unique((clip.astype(np.int32)>>8)&255)
            print('distinct levels in bits 17-24',len(bins))
            assert len(bins)>120, 'signal truncated before I2S'

def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('--lab',type=Path, default=Path('/mnt/d/muse-s3-emulation'))
    parser.add_argument('--codec',choices=sorted(FORMATS),default='pcm')
    parser.add_argument('--rate',type=int,choices=[44100,48000,88200,96000],default=44100)
    parser.add_argument('--depth',type=int,choices=[16,24],default=16)
    parser.add_argument('--exercise',action='store_true')
    parser.add_argument('--mp3-vbr',action='store_true',help='Use variable bitrate instead of 192 kb/s CBR')
    parser.add_argument('--seconds',type=int,default=5,choices=range(5,31),metavar='5..30')
    parser.add_argument('--output-dir', type=Path, default=ROOT/'build/bench',
                        help='Directory for emulator images and I2S captures')
    args=parser.parse_args()
    if args.codec in ('mp3','aac','m4a','opus','ogg') and (args.depth != 16 or args.rate > 48000):
        parser.error('test compressed lossy sources at 16 bit and up to 48 kHz')
    if args.mp3_vbr and args.codec != 'mp3':
        parser.error('--mp3-vbr requires --codec mp3')
    if args.codec == 'opus' and args.rate != 48000:
        parser.error('Opus output is 48 kHz, use --rate 48000')
    lab=args.lab
    out=args.output_dir/f'muse-edition-{args.codec}-{args.rate}-{args.depth}'
    if args.mp3_vbr:
        out = out.with_name(out.name + '-vbr')
    if args.seconds != 5:
        out = out.with_name(out.name + f'-{args.seconds}s')
    out.mkdir(parents=True,exist_ok=True)
    fixture(out,lab)
    targets=(997,1543)
    t=np.arange(args.rate*args.seconds)/args.rate
    signal_data=np.stack([np.sin(2*np.pi*f*t) for f in targets],axis=1)
    if args.depth==24:
        values=(signal_data*(4800*256)).astype('<i4')
        data=values.view('u1').reshape(-1,4)[:,:3].tobytes()
    else:data=(signal_data*4800).astype('<i2').tobytes()
    peaks = [4800 * 65536] * 2
    if args.codec != 'pcm':
        options = FORMATS[args.codec][2]
        if args.mp3_vbr:
            options = ['-c:a','libmp3lame','-q:a','2','-metadata','title=Muse VBR test']
        if args.codec in ('wav', 'aiff'):
            options = ['-c:a', 'pcm_s%d%s' % (args.depth, 'be' if args.codec == 'aiff' else 'le')]
        path = out / ('source.' + args.codec)
        subprocess.run(['ffmpeg','-y','-loglevel','error','-f','s%dle'%args.depth,'-ar',str(args.rate),
                        '-ac','2','-i','-',*options,str(path)],input=data,check=True)
        data = path.read_bytes()
        if args.exercise and args.codec in ('mp3','aac','m4a','opus','ogg'):
            peaks = reference_peaks(path, args.rate)
    for step in ['link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up']:
        subprocess.run(['ip',*step.split()],check=True)
    wav=out/'i2s.wav'
    wav.unlink(missing_ok=True)
    with listen(3483) as lms,listen(9095) as http,listen(3483,socket.SOCK_DGRAM) as udp,(out/'boot.log').open('wb') as log:
        proc=subprocess.Popen([str(lab/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu'),'--chip','esp32s3','--firmware',str(out/'flash.bin'),'--psram-size','8M','--i2c-dev','0:0x10','--net','tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk','--wifi-fw-ap-password','museradio','--cosim-tcp','127.0.0.1:5604','--batch-size','50000','--timeout','150s'],stdin=subprocess.DEVNULL,stdout=log,stderr=subprocess.STDOUT)
        monitor=None
        target=wav.with_stem(f'i2s-{args.rate}-2-32')
        target.unlink(missing_ok=True)
        try:
            for i in range(2):
                packet,addr=udp.recvfrom(1024)
                print('Discovery',packet,addr)
                assert packet.startswith(b'eJSON')
                if not i:
                    monitor=subprocess.Popen([sys.executable,str(lab/'esp-emu-src/tools/cosim-tcp.py'),'5604','i2s','--dout','17','--wav',str(wav),'--wav-by-rate'],stdout=log,stderr=subprocess.STDOUT)
            if args.exercise:
                st=call(addr[0],'/api/system')
                assert not st['lms']['connected'] and st['audio']['source']=='radio'
                assert b'id="playerForm"' in call(addr[0],'/system')
                print('Boot without LMS, radio selected, web interface OK')
            udp.sendto(b'EJSON\x049000CLIP\x049090',addr)
            probe(lms,http,data,args.codec,args.rate,args.depth,args.exercise)
            time.sleep(2)
        finally:
            if proc.poll() is None:proc.send_signal(signal.SIGINT)
            proc.wait(timeout=15)
            if monitor:
                try:monitor.wait(timeout=5)
                except subprocess.TimeoutExpired:
                    monitor.terminate()
                    monitor.wait(timeout=3)
    verify(target,targets,args.rate,args.depth,args.exercise,args.seconds,peaks,args.codec)
if __name__=='__main__':main()
