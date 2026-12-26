"""Migrate a disposable legacy player and exercise confirmed HTTPS updates on ESP-EMU.

Provide an already assembled B64 test image with synthetic credentials only.
The mock release server and ESP-EMU use a private network namespace.
"""
from pathlib import Path
import argparse
import hashlib
import json
import os
import shutil
import socket
import subprocess
import sys
import time
from contextlib import contextmanager
from bridge import Bridge
from github_server import GitHubServer
from smoke import HOST, SSID, PASSWORD, LAB, LabHTTP, ThreadingHTTPServer, api, tone, worker
sys.path.insert(0,str(Path(__file__).resolve().parents[1]/'migrate'))
from nvs import read as read_nvs

PLAYER = 0xc0000
DATA = slice(0xd000,0xf000)
APP = slice(PLAYER,None)
NVS = slice(0x9000,0xd000)

def bootcmd(args):
    return [args.lab/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu','--chip','esp32',
            '--firmware','test.bin','--psram-size','4M','--wifi-auth','wpa2-psk',
            '--wifi-ssid',SSID,'--wifi-password',PASSWORD,'--net','tap,ifname=muse-lab,net=10.89.0.0/24',
            '--batch-size','30000','--timeout','420s','--save-state']

@contextmanager
def guest(args,name,player=False):
    ports=['--cosim-tcp','127.0.0.1:5604','--uart-tcp','127.0.0.1:5605'] if player else []
    with Path(name+'.log').open('xb') as log:
        proc=subprocess.Popen(bootcmd(args)+ports,stdout=log,stderr=subprocess.STDOUT,stdin=subprocess.DEVNULL)
        try:
            yield proc
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=20)

def wait_line(proc,log,marker,timeout=140):
    until=time.monotonic()+timeout
    while time.monotonic()<until:
        data=Path(log).read_bytes() if Path(log).exists() else b''
        if marker in data:
            return
        if proc.poll() is not None or any(x in data for x in
            (b'MW: retry pending',b'MW: old player retained',b'Guru Meditation',b'abort()',b'assert failed')):
            raise RuntimeError((log,marker,data[-900:]))
        time.sleep(.025)
    raise TimeoutError((marker,data[-900:]))

def ready(proc):
    until=time.monotonic()+65
    while proc.poll() is None and time.monotonic()<until:
        try:
            s=api()
            # The first HTTP request can run between GOT_IP and startServices().
            if s['network']['connected'] and s['lms']['uptime']>=3:
                return s
        except (OSError,ConnectionError):
            pass
        time.sleep(.1)
    raise RuntimeError(Path('uart.log').read_bytes()[-900:])

def settings(s,e):
    assert s['board']==e['board'] and s['network']['connected'] and not s['network']['setup']
    a=s['audio']
    for k in ('profile','volume','preset','station'):
        assert a[k]==e[k],(k,a[k],e[k])
    assert len(s['presets'])==len(e['presets'])
    for i,expected in enumerate(e['presets']):
        assert s['presets'][i]==expected,('station',i,s['presets'][i],expected)
    for k in ('enabled','server'):
        assert s['lms'][k]==e['lms'][k],(k,s['lms'][k],e['lms'][k])
    if 'name' in e['lms']:
        assert s['lms']['name']==e['lms']['name'], (s['lms']['name'],e['lms']['name'])
    if a['profile']==4:
        assert a['imported_eq']
    if e['board']=='mangacast-wrover':
        assert s['optical_active']==s['optical']==e['optical']
    print('PASS migrated Wi-Fi, volume, profile',a['profile'],'selected station,',len(s['presets']),'presets, LMS and output')

def check(srv,action,expect,mode='ok'):
    srv.target='ota'
    srv.mode=mode
    start=len(srv.requests)
    action('/config.json',action='update-check')
    until=time.monotonic()+55
    while time.monotonic()<until:
        u=api()['update']
        if u['state']!='checking':
            break
        time.sleep(.15)
    assert u['state']==expect,(mode,u,srv.requests[start:][:1])
    paths=[v.split('?')[0] for v in srv.requests[start:]]
    assert paths and all(x.endswith('.ota') for x in paths), paths
    if mode in ('downgrade','reject','forbidden'):
        assert len(paths)==1
    print('PASS manifest',mode,u['state'],u['latest'],len(paths),'HTTPS requests')
    return u

def exercise(args,srv,phase):
    from peripherals import Fixture
    from optical import OpticalFixture
    expect=args.expect
    optical=expect['optical']
    pins=OpticalFixture() if optical else Fixture(args.board=='muse-luxe', args.board=='muse-proto')
    uart=None
    with guest(args,phase,True) as p:
        worker(pins.attach)
        try:
            uart=Bridge()
            s=ready(p)
            settings(s,expect)
            Path(phase+'.json').write_text(json.dumps(s,indent=2))
            v=s['update']['version']
            assert s['update']['build']==f'mwota:{args.board}:{v}'
            assert v==(args.version if phase=='after' else args.version-1)
            assert s['update']['state']==('error' if phase=='retained' else 'idle'),s['update']
            if expect['firmware']=='radio':
                pins.check_tone({},997,phase,timeout=60)
                pins.check_board()
            if phase=='retained':
                return
            action=uart.http if args.serial else api
            if args.offline or (args.github_player and phase=='after'):
                # This namespace has neither public DNS nor NTP. The release
                # build must fail visibly without selecting Recovery.
                prior_requests=len(srv.requests)
                action('/config.json',action='update-check')
                end=time.monotonic()+55
                while time.monotonic()<end:
                    current=api()
                    if current['update']['state']!='checking':
                        break
                    time.sleep(.2)
                u=current['update']
                assert u['state']=='error' and u['latest']==0 and u['version']==v,u
                assert len(srv.requests)==prior_requests
                api('/config.json',expected=400,action='update-install',version=args.version)
                settings(current,expect)
                Path('offline.json').write_text(json.dumps(current,indent=2))
                if expect['firmware']=='radio':
                    pins.check_tone({},997,'offline',timeout=60)
                print('PASS GitHub-target player offline, install unavailable,',u['error'])
                return
            if phase=='after':
                check(srv,action,'current')
                api('/config.json',expected=400,action='update-install',version=args.version)
                print('PASS exact signed image, updated player running, duplicate install refused')
                return
            assert not srv.requests
            api('/config.json',expected=400,action='update-install',version=args.version)
            if args.faults:
                for mode in ('corrupt','downgrade','reject','forbidden','truncated','oversized'):
                    check(srv,action,'error',mode)
                file=srv.assets/(args.board+'.ota')
                good=file.read_bytes()
                other='muse-luxe' if args.board!='muse-luxe' else 'mangacast-wrover'
                file.write_bytes((args.assets/(other+'.ota')).read_bytes())
                check(srv,action,'error')
                file.write_bytes(good)
                print('PASS wrong model with authentic signature')
            offer=check(srv,action,'available')
            Path('offer.json').write_text(json.dumps(api(),indent=2))
            assert offer['latest']==args.version and offer['bytes']==(args.assets/(args.board+'.bin')).stat().st_size
            api('/config.json',expected=400,action='update-install',version=args.version+1)
            assert api()['update']==offer
            action('/config.json',action='update-install',version=args.version)
            # The serial bridge may hold the last bytes while checking for frame headers.
            wait_line(p,'uart.log',b'MW: restarting for ',40)
            print('PASS explicit version approval over', 'serial' if args.serial else 'Wi-Fi')
        finally:
            if uart:
                uart.close()
                Path('uart.log').rename(phase+'-uart.log')

def rescue(args,srv,name,mode,marker):
    srv.target='bin'
    srv.mode=mode
    start=len(srv.requests)
    with guest(args,name) as p:
        wait_line(p,name+'.log',marker,210)
    paths=[p.split('?')[0] for p in srv.requests[start:]]
    assert len(paths)==2 and paths[0].endswith(f'/wrover-b{args.version}/{args.board}.bin'), paths
    return Path('test.bin').read_bytes()

def test(args,srv):
    chip=Path('test.bin')
    initial=chip.read_bytes()
    exercise(args,srv,'before')
    start=chip.read_bytes()
    if args.offline:
        assert start[APP]==initial[APP] and start[DATA]==initial[DATA]
        nvs=read_nvs(start[NVS])
        assert all(nvs.get(k)==v for k,v in read_nvs(initial[NVS]).items())
        assert ('mw-update','plan') not in nvs and ('mw-update','writing') not in nvs
        print('PASS',args.board,'offline check preserved old selector, settings and application')
        return
    assert start[APP]==initial[APP] and start[DATA]==b'\xff'*8192
    new=(args.assets/(args.board+'.bin')).read_bytes()
    assert new!=initial[PLAYER:PLAYER+len(new)]
    if args.faults:
        for mode in ('truncated','corrupt','oversized'):
            chip.write_bytes(start)
            retained=rescue(args,srv,mode,mode,b'MW: old player retained')
            assert retained[APP]==start[APP] and retained[DATA]!=start[DATA]
            assert retained[NVS]==start[NVS]
            print('PASS',mode,'download preserved every player byte and reselected old slot')
        exercise(args,srv,'retained')
        chip.write_bytes(start)
        cut=rescue(args,srv,'cut','ok',b'MW: written 1 MiB')
        assert cut[PLAYER:PLAYER+0x100000]==new[:0x100000]
        assert cut[PLAYER+0x200000:]==start[PLAYER+0x200000:]
        assert cut[DATA]==start[DATA]
        print('PASS real interruption while writing at 1 MiB')
        interrupted=rescue(args,srv,'retry','truncated',b'MW: retry pending')
        assert interrupted[APP]==cut[APP] and interrupted[DATA]==cut[DATA]
        print('PASS truncated retry never starts a partially overwritten player')
    done=rescue(args,srv,'install','ok',b'MW: verified flash')
    assert done[:0x9000]==initial[:0x9000] and done[0xf000:PLAYER]==initial[0xf000:PLAYER]
    assert done[DATA]!=start[DATA] and done[PLAYER:PLAYER+len(new)]==new
    print('PASS flash readback',hashlib.sha256(new).hexdigest())
    exercise(args,srv,'after')
    final=read_nvs(chip.read_bytes()[NVS])
    assert final['mw-update','running']==args.version
    assert ('mw-update','plan') not in final and ('mw-update','writing') not in final
    original=read_nvs(initial[NVS])
    assert all(final.get(k)==v for k,v in original.items())
    print('PASS all',len(original),'migrated NVS values byte-checked after reboot, update state cleared')
    print('PASS',args.board,args.expect['firmware'],'migration and signed HTTPS update')

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--lab',type=Path,default=LAB)
    for key in ('tls','assets','image','output','expect'):
        parser.add_argument('--'+key,type=Path,required=True)
    parser.add_argument('--version',type=int,default=65)
    modes=parser.add_mutually_exclusive_group()
    modes.add_argument('--faults',action='store_true')
    modes.add_argument('--offline',action='store_true',help='Test a GitHub-target B64 image without Internet access')
    parser.add_argument('--serial',action='store_true')
    parser.add_argument('--github-player', action='store_true',
                        help='Use the fixture Recovery to install the release player, then check its offline behavior')
    modes.add_argument('--current-only',action='store_true',help='Boot the migrated player and test the same-version response only')
    args=parser.parse_args()
    if not __debug__ or socket.if_nameindex()!=[(1,'lo')]:
        parser.error('Require assertions and unshare -Urn')
    args.expect=json.loads(args.expect.read_bytes())
    args.board=args.expect['board']
    assert args.board in ('muse-luxe','mangacast-wrover','muse-proto')
    args.lab=args.lab.resolve(strict=True)
    args.tls=args.tls.resolve(strict=True)
    args.assets=args.assets.resolve(strict=True)
    if args.github_player:
        assert not args.offline and not args.current_only
        image=(args.assets/(args.board+'.bin')).read_bytes()
        assert b'https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/download/wrover-updates/' in image
        assert b'10.89.0.1:8443' not in image
    sys.path.insert(0,str(args.lab/'esp-emu-src/tools'))
    raw=args.image.read_bytes()
    assert len(raw)==4194304 and SSID.encode() in raw[NVS] and PASSWORD.encode() in raw[NVS]
    for part in (raw[0x10000:PLAYER],raw[APP]):
        assert args.board.encode() in part
        assert (b'10.89.0.1:8443' in part) == (not args.offline)
        if args.offline:
            assert b'https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/download/' in part
    args.output.mkdir(parents=True,exist_ok=False)
    os.chdir(args.output)
    Path('test.bin').write_bytes(raw)
    assets=Path('assets')
    assets.mkdir()
    for ext in ('.ota','.bin'):
        shutil.copyfile(args.assets/(args.board+ext),assets/(args.board+ext))
    for line in ('link set lo up','tuntap add dev muse-lab mode tap',
                 'addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up'):
        subprocess.run(['ip',*line.split()],check=True)
    radio=ThreadingHTTPServer((HOST,9000),LabHTTP)
    radio.icy=False
    radio.audio={'/lab.mp3':tone(997)}
    radio.requests=[]
    worker(radio.serve_forever)
    try:
        with GitHubServer(args.tls,assets,version=args.version) as srv:
            if args.current_only:
                exercise(args,srv,'after')
                print('PASS',args.board,args.expect['firmware'],'cold start after migration')
            else:
                test(args,srv)
    finally:
        radio.shutdown()
        radio.server_close()

if __name__=='__main__':
    main()
