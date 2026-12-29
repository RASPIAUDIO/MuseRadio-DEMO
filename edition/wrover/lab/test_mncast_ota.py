"""ESP-EMU only. Run in unshare -Urn with two signed HTTPS fixture versions."""
import argparse
import os
from pathlib import Path
import socket
import subprocess
import sys
import time

from github_ota import (APP, DATA, HOST, LAB, NVS, PLAYER, Bridge, GitHubServer,
                        LabHTTP, ThreadingHTTPServer, api, guest, read_nvs, ready,
                        rescue, tone, wait_line, worker)
from smoke import image


def wait_state(test, seconds=30):
    end = time.monotonic() + seconds
    last = -10
    while True:
        state = api()
        if state['lms']['uptime']-last>=10 or state['update']['state']=='error':
            last=state['lms']['uptime']
            print('sample',last,state['lms']['ram'],state['update'],state['audio']['buffer_events'])
        if test(state):
            return state
        if state['update']['state']=='error':
            raise RuntimeError(state['update'])
        if time.monotonic() >= end:
            raise TimeoutError((state['update'], state['audio'], state['lms']['uptime']))
        # Leave room for TLS and the stream on the emulated lwIP stack.
        time.sleep(2 if seconds>30 else .45)


def panel(stage, seconds=30):
    return wait_state(lambda s: s['update']['oled'] == stage, seconds)


def snapshot(s):
    return (s['presets'], s['audio']['volume'], s['audio']['preset'], s['led'], s['optical'])


def run_player(args, srv, after=False):
    from peripherals import Fixture
    pins = Fixture(False)
    name = 'after' if after else 'before'
    with guest(args, name, True) as proc:
        worker(pins.attach)
        serial = Bridge()
        try:
            if after:
                # The short success message can expire before DHCP completes.
                end = time.monotonic()+15
                while not any(pins.display) and time.monotonic()<end:
                    time.sleep(.05)
                time.sleep(.15)
                pins.save_screen('result')
            s = ready(proc)
            assert s['board'] == args.board and s['oled']
            assert s['update']['version'] == args.version - int(not after)
            pins.check_tone({}, 997, name, timeout=60)
            pins.check_board()
            if after:
                assert snapshot(s) == args.user
                api('/config.json', action='update-check')
                u = wait_state(lambda v: v['update']['state']=='current')['update']
                assert not u['automatic'] and not u['latest']
                print('PASS new player, audio, preferences, manual check and no repeat prompt')
                return

            args.user = snapshot(s)
            assert not srv.requests and s['update']['state']=='idle'
            offer = panel(1, 300)
            u = offer['update']
            assert u['automatic'] and u['checks']==1 and u['latest']==args.version
            assert offer['lms']['uptime']>=44
            assert all(p.split('?')[0].endswith('.ota') for p in srv.requests)
            pins.save_screen('notice')
            pins.check_tone(pins.mark(),997,'during-offer')
            pins.click()
            panel(2)
            pins.save_screen('review')
            pins.louder()
            assert snapshot(panel(0)) == args.user
            assert all('.bin' not in p for p in srv.requests)
            print('PASS automatic check, metadata-only offer, live I2S and turn to postpone')
            # Ask again through the normal settings endpoint. No install request
            # is sent over HTTP or UART. Only two new presses on GPIO0 can approve.
            api('/config.json', action='update-check')
            again = panel(1)
            assert not again['update']['automatic']
            wait_state(lambda s: s['lms']['uptime']>=again['lms']['uptime']+2)
            pins.click()
            review = panel(2)
            assert snapshot(review)==args.user and not review['audio']['stopped']
            assert all('.bin' not in p for p in srv.requests)
            wait_state(lambda s: s['lms']['uptime']>=review['lms']['uptime']+2)
            pins.click()
            wait_line(proc, 'uart.log', b'MW: restarting for ', 35)
            pins.save_screen('installing')
            print('PASS physical two-click approval via emulated GPIO0')
        finally:
            serial.close()
            Path('uart.log').rename(name+'-uart.log')


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    for key in ('tls','assets','image','output'):
        cli.add_argument('--'+key,type=Path,required=True)
    cli.add_argument('--version',type=int,required=True,help='Version offered by the test server')
    cli.add_argument('--lab',type=Path,default=LAB)
    args = cli.parse_args()
    if not __debug__ or socket.if_nameindex()!=[(1,'lo')]:
        cli.error('Use unshare -Urn with assertions enabled')
    args.board='mangacast-wrover'
    for attr in ('lab','tls','assets','image'):
        setattr(args,attr,getattr(args,attr).resolve(strict=True))
    sys.path.insert(0,str(args.lab/'esp-emu-src/tools'))
    args.output.mkdir(parents=True,exist_ok=False)
    os.chdir(args.output)
    image(args.image,args.board,ota_layout=True)
    chip=Path('test.bin')
    original=chip.read_bytes()
    assert b'10.89.0.1:8443' in original[0x10000:PLAYER]
    new=(args.assets/(args.board+'.bin')).read_bytes()
    assert b'10.89.0.1:8443' in new
    for line in ('link set lo up','tuntap add dev muse-lab mode tap',
                 'addr add 10.89.0.1/24 dev muse-lab','link set muse-lab up'):
        subprocess.run(['ip',*line.split()],check=True)
    radio=ThreadingHTTPServer((HOST,9000),LabHTTP)
    radio.icy=False
    radio.audio={'/lab.mp3':tone(997)}
    radio.requests=[]
    worker(radio.serve_forever)
    try:
        with GitHubServer(args.tls,args.assets,version=args.version) as srv:
            run_player(args,srv)
            start=chip.read_bytes()
            assert start[APP]==original[APP] and start[DATA]==b'\xff'*8192
            done=rescue(args,srv,'recovery','ok',b'MW: verified flash')
            assert done[PLAYER:PLAYER+len(new)]==new
            assert done[0xf000:PLAYER]==original[0xf000:PLAYER]
            run_player(args,srv,True)
            final=read_nvs(chip.read_bytes()[NVS])
            assert final['mw-update','running']==args.version
            assert ('mw-update','plan') not in final and ('mw-update','writing') not in final
            assert all(final.get(k)==v for k,v in read_nvs(original[NVS]).items())
            print('PASS signed transfer, flash readback and original NVS entries')
    finally:
        radio.shutdown()
        radio.server_close()


if __name__=='__main__':
    main()
