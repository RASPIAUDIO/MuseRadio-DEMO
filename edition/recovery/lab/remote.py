"""ESP32-S3 IR test using demodulated NEC pulses on GPIO47. Synthetic data only.
Run under unshare -Urn in a fresh directory, passing WEB, BUILD, SEED and EMU
as for sim.py. Never flash this emulator image to a device.
"""
from pathlib import Path
import sys, subprocess, time, json, http.client
from layout import APP, FS, T, SEL, SIZE, FF, install, check, sha256

web, build, seed, emu = map(Path, sys.argv[1:5])
sys.path.insert(0, str(emu.parents[1] / 'esp-emu-src/tools/cosim_tcp'))
import wire

def make_image():
    image = bytearray(FF * SIZE)
    fs = seed.read_bytes()
    check(len(fs) == 917504 and b'Lab FM' in fs and b'?custom=1' in fs, 'Generate the radio-art seed first')
    app = (build/'firmware.bin').read_bytes()
    check(app[12:14] == b'\x09\0' and sha256(app[:-32]).digest() == app[-32:], 'bad S3 app')
    table = (build/'partitions.bin').read_bytes()
    check(sha256(table).hexdigest() == '72939a5b7e10eaffda4d6696090afdd161999256f465556107cdbc30e400d1ff', 'layout B required')
    install(image, 0, (web/'bootloader.bin').read_bytes())
    install(image, T, table)
    install(image, SEL, (web/'boot_app0.bin').read_bytes())
    install(image, FS, fs)
    install(image, APP, app)
    Path('ir.bin').write_bytes(image)

def system(action=None):
    c=http.client.HTTPConnection('10.89.0.2',80,timeout=6)
    try:
        c.request('POST' if action else 'GET','/api/remote' if action else '/api/system',action,
                  {'X-Muse-Settings':'1','Content-Type':'application/x-www-form-urlencoded'})
        response=c.getresponse()
        assert response.status==200,response.status
        return json.loads(response.read())
    finally:c.close()

def audio():
    return system()['audio']

def expect(**fields):
    time.sleep(2.4)
    end = time.monotonic() + 28
    result = {}
    while time.monotonic() < end:
        try:
            result = audio()
            if all(result.get(k) == v for k,v in fields.items()):
                print('PASS',fields,flush=True)
                return result
        except (OSError, http.client.HTTPException):
            pass
        time.sleep(.35)
    raise RuntimeError((fields, {k:result.get(k) for k in ('volume','station','preset','source')}))

def send(c, key, repeats=0):
    # The receiver output idles high, active-low mark, MSB first on the wire.
    word = (0x00ff << 16) | key
    widths = [9000,4500]
    for i in reversed(range(32)):
        widths.extend([560,1690 if word & (1 << i) else 560])
    widths.append(560)
    for n in range(repeats):
        widths.extend([110000 - (11810 if n else sum(widths)),9000,2250,560])
    wire.send(c,wire.pulse_drive(0,47,0,[w*1000 for w in widths]))

def test():
    expect(source='radio', volume=64)
    with wire.connect(5604) as c:
        wire.send(c,wire.register('handset',wire.gpio_claim(1<<47)))
        wire.send(c,wire.gpio_drive(0,47,1))
        time.sleep(5.0)
        if 'stopped' in audio():
            send(c,0x609f,12)
            expect(source='radio',volume=64,stopped=True)
            send(c,0x02fd)
            expect(volume=65,stopped=True)
            send(c,0x12ed)
            expect(volume=64,stopped=True)
            send(c,0x609f,12)
            expect(volume=64,stopped=False)
            assert system('action=learn')['ok']
            send(c,0x1ee1)
            expect(volume=64,stopped=False)
            code=system()['ir']['pending']
            assert code==0x00ff1ee1
            assert system(f'action=save&slot=11&code={code}')['ok']
            send(c,0x1ee1,6)
            expect(volume=64,stopped=True)
            send(c,0x1ee1)
            expect(volume=64,stopped=False)
            assert system('action=reset')['ok']
            print('PASS stock hold, level independence and learned radio toggle',flush=True)
        if 'ir' in system():
            assert system('action=learn')['ok']
            send(c,0x02fd,4)
            expect(volume=64)
            code=system()['ir']['pending']
            assert code==0x00ff02fd
            assert system(f'action=save&slot=1&code={code}')['ok']
            assert system()['ir']['codes'][1]==code
            send(c,0x02fd)
            expect(volume=63)
            assert system('action=reset')['ok']
            assert not any(system()['ir']['codes'])
            send(c,0x02fd)
            expect(volume=64)
            print('PASS IR capture, repeat suppression, reassignment, factory reset',flush=True)
        send(c,0x02fd)
        expect(volume=65)
        send(c,0x12ed)
        expect(volume=64)
        send(c,0x807f,7)
        expect(volume=0)
        time.sleep(3.2)
        expect(volume=0)
        send(c,0x807f)
        expect(volume=64)
        # One initial step plus repeats at 440 and 660 ms.
        send(c,0x02fd,7)
        expect(volume=67)
        send(c,0x12ed,7)
        expect(volume=64)
        # This fixture has no LMS server and no USB host. B64 skips the
        # standby page, while earlier builds always offered it.
        has_usb = system().get('display', {}).get('usb_host', True)
        send(c,0xc03f)
        if not has_usb:
            time.sleep(1.2)
        expect(source='usb-audio' if has_usb else 'radio')
        send(c,0xc03f)
        expect(source='radio')
        send(c,0xd02f)
        expect(preset=2)
        send(c,0x20df)
        time.sleep(1.6)
        send(c,0x906f)
        expect(preset=2)
        send(c,0x20df)
        time.sleep(1.7)
        send(c,0x609f)
        expect(preset=3)

if __name__ == '__main__':
    make_image()
    for step in ['link set lo up','tuntap add dev muse-lab mode tap','addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up']:
        subprocess.run(['ip',*step.split()],check=True)
    with open('ir.log','wb') as out:
        proc = subprocess.Popen([str(emu),'--chip','esp32s3','--firmware','ir.bin','--psram-size','8M','--i2c-dev','0:0x10','--net','tap,ifname=muse-lab,net=10.89.0.0/24','--wifi-auth','wpa2-psk','--wifi-fw-ap-password','museradio','--cosim-tcp','127.0.0.1:5604','--batch-size','5000','--timeout','200s'],stdin=subprocess.DEVNULL,stdout=out,stderr=subprocess.STDOUT)
        try:
            time.sleep(13)
            test()
        finally:
            proc.terminate()
            proc.wait(timeout=10)
