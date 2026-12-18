"""Isolated radio / LMS cover regression. Run with unshare -Urn, as in bench-muse-edition.py.
First run --seed <folder> with an empty folder, then package that folder with
mklittlefs -b 4096 -p 256 -s 917504 -c <folder> <private-lab>/sta-littlefs.bin.
Use a dedicated lab with the esp-emu binary and matching tools. Never use a real dump.
"""
import argparse, json, runpy, signal, socket, struct, subprocess, threading, time, zlib
from pathlib import Path
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

tools = Path(__file__).resolve().parent
root = tools.parent
old = 'http://live02.rfi.fr/rfimonde-96k.mp3'
new = 'http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3'
parser = argparse.ArgumentParser()
parser.add_argument('--seed', type=Path)
parser.add_argument('--lab', type=Path)
args = parser.parse_args()
if args.seed:
    fs = args.seed
    fs.mkdir(parents=True, exist_ok=True)
    assert not list(fs.iterdir())
    (fs/'wifi.json').write_bytes(b'{"networks":[{"ssid":"myssid","pwd":"mypassword"}]}')
    (fs/'screenV.png').write_bytes((root/'targets/muse-radio/RadioV01/data/screenV.png').read_bytes())
    (fs/'station').write_bytes(b'0\n')
    (fs/'nameS').write_bytes(b'Lab FM\r\nRFI Monde\r\nCustom\r\n')
    (fs/'linkS').write_bytes(('http://10.89.0.1:9000/lab.mp3\r\n'+old+'\r\n'+old+'?custom=1\r\n').encode())
    (fs/'radio_catalog.csv').write_bytes(('RFI Monde|News|FR|'+old+'\r\n').encode())
    raise SystemExit
if not args.lab:
    parser.error('specify --seed or --lab')

bench = runpy.run_path(str(tools/'bench-muse-edition.py'))
lab = args.lab.resolve()
out = root/'build/bench/radio-art'
out.mkdir(parents=True, exist_ok=True)
bench['fixture'](out,lab)
for step in ['link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up']:
    subprocess.run(['ip',*step.split()],check=True)
mp3=subprocess.check_output(['ffmpeg','-loglevel','error','-f','lavfi','-i','sine=frequency=997:duration=14','-ar','44100','-ac','2','-b:a','96k','-f','mp3','-'])
def chunk(k,b):
    return struct.pack('>I',len(b))+k+b+struct.pack('>I',zlib.crc32(k+b))
png=b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',120,120,8,2,0,0,0))+chunk(b'IDAT',zlib.compress((b'\x00'+b'\x35\x94\xcc'*120)*120))+chunk(b'IEND',b'')
class Station(BaseHTTPRequestHandler):
    loads=0
    def reply(self,status,data,mime):
        self.send_response(status)
        self.send_header('Content-Type',mime)
        self.send_header('Content-Length',str(len(data)))
        self.end_headers()
        self.wfile.write(data)
    def do_GET(self):
        if self.path=='/lab.mp3':
            self.send_response(200)
            self.send_header('Content-Type','audio/mpeg')
            self.send_header('icy-name','Lab FM')
            self.send_header('icy-logo','http://10.89.0.1:9000/logo.png')
            self.send_header('icy-metaint','8192')
            self.end_headers()
            title=b"StreamTitle='The Band - Sunday';"
            meta=title.ljust((len(title)+15)//16*16,b'\0')
            try:
                offset=0
                while True:
                    data=(mp3+mp3)[offset:offset+8192]
                    offset=(offset+8192)%len(mp3)
                    self.wfile.write(data+bytes([len(meta)//16])+meta)
                    time.sleep(.16)
            except OSError:
                return
        elif self.path=='/logo.png':
            Station.loads+=1
            if Station.loads>1:
                return self.reply(200,png,'image/png')
        elif self.path=='/plugins/test/album.png':
            return self.reply(200,png,'image/png')
        self.reply(404,b'no thumbnail','text/plain')
    def do_POST(self):
        data=json.loads(self.rfile.read(int(self.headers['content-length'])))
        tags=data['params'][1][-1]
        assert 'K' in tags and 'N' in tags
        row=dict(artist='Artist',title='Song',remote_title='LMS FM',artwork_url='/plugins/test/album.png')
        self.reply(200,json.dumps(dict(id=1,result=dict(remote=1,playlist_loop=[row]))).encode(),'application/json')

def observe(ip,expected,timeout):
    last=None
    end=time.monotonic()+timeout
    while time.monotonic()<end:
        st=bench['call'](ip,'/api/system')['audio']
        now={k:st.get(k) for k in expected}
        if now!=last: print(now,flush=True)
        if now==expected: return
        last=now
        time.sleep(.5)
    raise AssertionError((expected,last))

with ThreadingHTTPServer((bench['HOST'],9000),Station) as server,bench['listen'](3483) as slim,bench['listen'](9095) as audio,bench['listen'](3483,socket.SOCK_DGRAM) as udp,(out/'boot.log').open('wb') as log:
    threading.Thread(target=server.serve_forever,daemon=True).start()
    emu=lab/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu'
    proc=subprocess.Popen([str(emu),'--chip','esp32s3','--firmware',str(out/'flash.bin'),'--psram-size','8M','--i2c-dev','0:0x10','--net','tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk','--wifi-fw-ap-password','museradio','--cosim-tcp','127.0.0.1:5604','--batch-size','50000','--timeout','180s'],stdin=subprocess.DEVNULL,stdout=log,stderr=subprocess.STDOUT)
    try:
        _,addr=udp.recvfrom(1024)
        ip=addr[0]
        for attempt in range(45):
            try:
                html=bench['call'](ip,'/system?presets=1').decode()
                break
            except OSError:
                if attempt==44: raise
                time.sleep(.5)
        assert new in html and old+'?custom=1' in html
        print('PASS RFI migration, custom URL retained')
        observe(ip,dict(station='Lab FM',title='Sunday',artist='The Band',cover_sent=True),48)
        assert Station.loads>=2
        print('PASS ICY artwork recovery')
        udp.sendto(b'EJSON\x049000CLIP\x049090',addr)
        with slim.accept()[0] as client:
            client.settimeout(30)
            h=bench['exact'](client,8)
            assert h[:4]==b'HELO'
            bench['exact'](client,int.from_bytes(h[4:],'big'))
            threading.Thread(target=bench['serve'],args=(audio,mp3,[]),daemon=True).start()
            msg=b'strms1m????'+bytes([32,0,0,48,0,10,0])+struct.pack('>IHI',0,9095,0)+b'GET /tone HTTP/1.0\r\nHost: lab\r\n\r\n'
            for packet in [b'aude\x01\x01',msg]:
                client.sendall(struct.pack('>H',len(packet))+packet)
            observe(ip,dict(station='LMS FM',artist='Artist',title='Song',cover_sent=True),43)
            print('PASS LMS remote station and alternate artwork')
    finally:
        if proc.poll() is None:proc.send_signal(signal.SIGINT)
        proc.wait(timeout=15)
        server.shutdown()
