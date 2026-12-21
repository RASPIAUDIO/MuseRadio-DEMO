"""ESP32-S3 test. Run in an empty directory under unshare -Urn, with synthetic Lab FM only.
Arguments: LAB WEB BUILD SEED JPEG. The JPEG must be a 320x240 browser export.
"""
from pathlib import Path
import base64, contextlib, http.client, json, runpy, socket, struct, subprocess, sys, time, urllib.parse, zlib
from layout import APP, FS, T, SEL, SIZE, FF, BL, install, digest, sha256

LAB, WEB, BUILD, SEED, IMAGE = (Path(s).resolve() for s in sys.argv[1:6])
PAYLOAD = IMAGE.read_bytes()
assert PAYLOAD[:2] == b'\xff\xd8' and 1536 < len(PAYLOAD) <= 49152
CRC = zlib.crc32(PAYLOAD)
ENDPOINT = '/api/startup-image'


def form(op, **fields):
    return urllib.parse.urlencode(dict(op=op, **fields)).encode()


def parts(data):
    for offset in range(0, len(data), 1536):
        yield offset, base64.urlsafe_b64encode(data[offset:offset+1536]).decode()


def cdc(self, interface, inn):
    """Use the same Improv settings envelopes as SerialConfig/transport.js."""
    yield self.control(0x21, 0x20, 0, interface-1, data=struct.pack('<IBBB',115200,0,0,8))
    yield self.control(0x21, 0x22, 3, interface-1)

    def transfer(cmd, ident, data=b''):
        packet = bytes([0x80,3+len(data),ord(cmd),ident,0]) + data
        frame = b'IMPROV' + bytes([1,3,len(packet)]) + packet
        yield dict(endpoint=0x02, data=b'\n'+frame+bytes([sum(frame)&255]), at=self.bus.now+(650_000_000 if cmd=="I" else 0), timeout_us=1000000)
        buf = result = b''
        for _ in range(180):
            _, block, _ = yield dict(endpoint=inn['addr'], length=64, timeout_us=3000000)
            buf += block
            while (i := buf.find(b'IMPROV\x01\x84')) >= 0 and len(buf) >= i+9:
                n = buf[i+8]+10
                if len(buf)<i+n: break
                msg,buf = buf[i:i+n],buf[i+n:]
                assert sum(msg[:-1])&255 == msg[-1] and msg[9:11]==bytes((ident,0))
                if cmd=='I' and msg[11]==4: return msg[12:-1]
                if msg[11] in (0,2): return result
                assert msg[11]==1, msg[12:-1]
                result += msg[12:-1]
        raise TimeoutError('CDC response')

    def post(n, op, **args):
        body = form(op, **args)
        yield from transfer('B', n, struct.pack('<BBH',1,1,len(body))+ENDPOINT.encode())
        for i in range(0,len(body),240):
            yield from transfer('W', n, body[i:i+240])
        raw = yield from transfer('R', n)
        head,body=raw.split(b'\r\n\r\n',1)
        assert b' 200 ' in head, (head,body[:120])
        return json.loads(body)

    assert (yield from transfer('I',1))==b'muse-s3'
    print('PASS USB profile',flush=True)
    assert (yield from post(2,'info'))['size']==0
    start = yield from post(3,'start',size=len(PAYLOAD),crc=CRC)
    for n,(offset,data) in enumerate(parts(PAYLOAD),4):
        r = yield from post(n,'part',id=start['id'],offset=offset,data=data)
        assert r['next']==min(offset+1536,len(PAYLOAD))
    assert (yield from post(40,'finish',id=start['id']))['crc']==CRC
    first=yield from post(41,'read',offset=0,crc=CRC)
    assert base64.b64decode(first['data'])==PAYLOAD[:1536]
    print('PASS CDC write and preview',flush=True)


if sys.argv[6:]==['--usb']:
    tools=LAB/'esp-emu-src/tools'
    sys.path.insert(0,str(tools))
    from cosim_tcp.devices.usb_host import UsbHost
    UsbHost.cdc=cdc
    sys.argv=[str(tools/'cosim-tcp.py'),'5604','usb-host','--cdc-bytes','1']
    runpy.run_path(sys.argv[0],run_name='__main__')
    sys.exit()


def request(path, data=None, expected=200, auth=True):
    c=http.client.HTTPConnection('10.89.0.2',80,timeout=10)
    try:
        headers={'Content-Type':'application/x-www-form-urlencoded'}
        if auth: headers['X-Muse-Settings']='1'
        c.request('GET' if data is None else 'POST',path,data,headers)
        r=c.getresponse()
        out=r.read()
        assert r.status==expected,(r.status,out[:120])
        return out
    finally:
        c.close()


def post(op, expected=200, **args):
    out=request(ENDPOINT,form(op,**args),expected)
    return json.loads(out) if expected==200 else None


def wait_ready():
    end=time.monotonic()+80
    while time.monotonic()<end:
        try:
            state=json.loads(request('/api/system'))
            assert state['layout']=='B'
            return
        except OSError:
            time.sleep(.5)
    raise TimeoutError('No Wi-Fi connection')


@contextlib.contextmanager
def boot(name, image):
    cmd=[LAB/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu','--chip','esp32s3',
         '--firmware',image,'--psram-size','8M','--i2c-dev','0:0x10','--net',
         'tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk',
         '--wifi-fw-ap-password','museradio','--cosim-tcp','127.0.0.1:5604',
         '--control-tcp','127.0.0.1:5564','--batch-size','30000','--timeout','420s']
    with open(name+'.log','xb') as log:
        proc=subprocess.Popen(cmd,stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
        try:
            wait_ready()
            yield
        finally:
            proc.terminate()
            proc.wait(timeout=10)
    text=Path(name+'.log').read_bytes()
    assert text.count(b'Boot reset_reason=')==1 and b'Guru Meditation' not in text


def dump(path):
    dst=Path(path).resolve()
    assert not dst.exists()
    with socket.create_connection(('127.0.0.1',5564),timeout=10) as c:
        c.sendall(('read-region 0 0x800000 '+str(dst)+'\n').encode())
        c.recv(320)
    assert dst.stat().st_size==SIZE and dst.read_bytes()[APP:]==raw[APP:]


def upload(data,expected=200,crc=None):
    tx=post('start',size=len(data),crc=zlib.crc32(data) if crc is None else crc)['id']
    for off,b in parts(data):
        assert post('part',id=tx,offset=off,data=b)['next']==min(off+1536,len(data))
    return post('finish',expected,id=tx)


def verify():
    assert post('info')=={'size':len(PAYLOAD),'crc':CRC}
    result=b''.join(base64.b64decode(post('read',offset=i,crc=CRC)['data']) for i,_ in parts(PAYLOAD))
    assert result==PAYLOAD


assert __debug__ and not list(Path.cwd().iterdir())
player=(BUILD/'firmware.bin').read_bytes()
seed=SEED.read_bytes()
assert len(seed)==917504 and all(s in seed for s in (b'Lab FM',b'Custom',b'?custom=1',b'myssid'))
assert b'/api/startup-image' in player and sha256(player[:-32]).digest()==player[-32:]
assert digest((WEB/'bootloader.bin').read_bytes())==BL
assert digest((BUILD/'partitions.bin').read_bytes())=='72939a5b7e10eaffda4d6696090afdd161999256f465556107cdbc30e400d1ff'
raw=bytearray(FF*SIZE)
for at,data in ((0,(WEB/'bootloader.bin').read_bytes()),(T,(BUILD/'partitions.bin').read_bytes()),
                (SEL,(WEB/'boot_app0.bin').read_bytes()),(FS,seed),(APP,player)):
    install(raw,at,data)
Path('clean.bin').write_bytes(raw)
assert [name for _, name in socket.if_nameindex()]==['lo']
for arg in ('link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up'):
    subprocess.run(['ip',*arg.split()],check=True)
with boot('first','clean.bin'):
    assert b'bootPreview' in request('/system')
    presets=request('/system?presets=1')
    assert post('info')['size']==0
    request(ENDPOINT,form('reset'),403,False)
    post('start',400,size=49153,crc=0)
    assert upload(PAYLOAD)['crc']==CRC
    verify()
    print('PASS local upload, header check and readback')
    upload(PAYLOAD,422,CRC^1)
    upload(b'X'*100,422)
    # A perfectly readable JPEG with a different intrinsic size is not a splash.
    sof=PAYLOAD.find(b'\xff\xc0')
    if sof>=0 and PAYLOAD[sof+5:sof+9]==struct.pack('>HH',240,320):
        upload(PAYLOAD[:sof+7]+struct.pack('>H',319)+PAYLOAD[sof+9:],422)
    # A missing chunk or another browser must not replace the saved image.
    stale=post('start',size=len(PAYLOAD),crc=CRC)['id']
    tx=post('start',size=len(PAYLOAD),crc=CRC)['id']
    post('finish',409,id=stale)
    post('part',400,id=tx,offset=1536,data='AA==')
    post('finish',422,id=tx)
    verify()
    print('PASS oversize, wrong CRC, invalid JPEG, stale client, partial and out-of-order uploads')
    assert upload(PAYLOAD)['crc']==CRC
    dump('custom.bin')
with boot('custom','custom.bin'):
    verify()
    assert b'Custom startup image 320x240' in Path('custom.log').read_bytes()
    assert request('/system?presets=1')==presets
    assert post('reset')['size']==0
    dump('restored.bin')
    print('PASS reboot, decode, preset list, reset')
with boot('original','restored.bin'):
    assert b'Custom startup image' not in Path('original.log').read_bytes()
    assert post('info')['size']==0
    print('PASS original logo on next boot')
    with open('usb.log','wb') as log:
        task=subprocess.Popen([sys.executable,'-u',*sys.argv,'--usb'],stdout=log,stderr=subprocess.STDOUT)
        try:
            end=time.monotonic()+95
            while time.monotonic()<end and task.poll() is None and b'PASS CDC' not in Path('usb.log').read_bytes():
                time.sleep(.25)
            assert b'PASS CDC' in Path('usb.log').read_bytes(),'Check usb.log'
        finally:
            if task.poll() is None: task.terminate()
            task.wait(timeout=8)
    verify()
    print('PASS Web Serial protocol, USB write and read, Wi-Fi readback')
