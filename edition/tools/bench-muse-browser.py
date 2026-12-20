"""Front-panel LMS integration test against a private, deterministic SlimProto/JSON-RPC peer.

Run under WSL with the same lab as bench-muse-edition.py:
unshare -Urn /mnt/d/muse-s3-emulation/net-venv/bin/python tools/bench-muse-browser.py
"""
import argparse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
from pathlib import Path
import runpy
import signal
import socket
import subprocess
import sys
import threading
import time

bench = runpy.run_path(str(Path(__file__).with_name('bench-muse-edition.py')))
requests = []


class Rpc(BaseHTTPRequestHandler):
    def do_POST(self):
        data = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        player, cmd = data['params']
        assert self.path == '/jsonrpc.js' and player and data['method'] == 'slim.request'
        print('RPC', cmd, flush=True)
        requests.append(cmd)
        results = {
            'artists': {'count': 1, 'artists_loop': [{'artist': 'Émilie', 'id': 5}]},
            'albums': {'count': 1, 'albums_loop': [{'album': 'First album', 'id': 42}]},
            'titles': {'count': 2, 'titles_loop': [{'title': 'First', 'id': 6}, {'title': 'Second', 'id': 7}]},
            'podcasts': {'count': 1, 'loop_loop': [{'title':'Lab podcast','id':'p.1','hasitems':1}]},
            'favorites': {'count': 0, 'loop_loop': []},
            'playlists': {'count': 1, 'playlists_loop': [{'playlist': 'Mix', 'id': 9}]},
            'radios': {'count': 1, 'radioss_loop': [{'name': 'Music', 'cmd': 'music'}]},
        }
        reply = json.dumps({'id': data['id'], 'result': results.get(cmd[0], {})}).encode()
        self.send_response(200)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(reply)))
        self.end_headers()
        self.wfile.write(reply)

    def log_message(self, *args):
        pass


def panel(lab, keys):
    sys.path.insert(0, str(lab / 'esp-emu-src/tools'))
    from cosim_tcp.device import Device, Session
    from cosim_tcp import wire

    class Panel(Device):
        due = 0

        def claims(self):
            return [wire.analog_claim(1), wire.gpio_claim((1 << 6) | (1 << 7) | (1 << 45))]

        def start(self, now):
            self.bus.send(wire.analog_drive(now, 1, 3200))
            for pin in (6, 7, 45):
                self.bus.drive(pin, True)

        def tick(self, now):
            if now < self.due:
                return
            key = keys.readline().strip()
            if not key:
                self.due = now + 30000000
                return
            print('Key', key, now // 1000000, flush=True)
            if key == 'down':
                for i, pin in enumerate((7, 6, 7, 6)):
                    self.bus.drive(pin, i >= 2, now + 10000000 * (i + 1))
            elif key == 'click':
                self.bus.drive(45, False, now + 5000000)
                self.bus.drive(45, True, now + 130000000)
            else:
                mv = {'check': 728, 'home': 1455, 'now': 1830, 'back': 383}[key]
                self.bus.send(wire.analog_drive(now + 5000000, 1, mv))
                self.bus.send(wire.analog_drive(now + 140000000, 1, 3200))
            self.due = now + 550000000

    Session(5604, [Panel(None)], name='muse-buttons').run()


def wait_for(predicate, description, timeout=35):
    start = time.monotonic()
    while time.monotonic() - start < timeout:
        if predicate():
            print('PASS', description, flush=True)
            return
        time.sleep(0.25)
    raise AssertionError(description)


def exercise(udp, slim, addr, out):
    def keys(sequence):
        with (out / 'buttons').open('a') as f:
            for key in sequence.split():
                print(key, file=f)

    def expect(source, online, page=False, menu=False):
        history = []
        def match():
            state = bench['call'](addr[0], '/api/system')
            lms = state['lms']
            current = (state['audio']['source'], lms['connected'], lms['browser_available'],
                       lms['page'], lms['browsing'])
            if not history or current != history[-1]:
                history.append(current)
                print('Observed', current, flush=True)
            return current == (source, online, online, page, menu)
        wait_for(match, (source, online, page, menu))

    def connect():
        udp.sendto(b'EJSON\x049001CLIP\x049090', addr)
        conn = slim.accept()[0]
        assert bench['exact'](conn, 4) == b'HELO'
        return conn

    expect('radio', False)
    keys('check')
    expect('usb-audio', False)
    keys('check')
    expect('radio', False)
    with connect():
        expect('radio', True)
        keys('check check click')
        expect('usb-audio', True, True, True)
        keys('down click home down down click home down down down click home down down down down click')
        wait_for(lambda: any(c[0] == 'artists' for c in requests), 'Artists')
        assert {'favorites', 'radios', 'podcasts'} <= {c[0] for c in requests}
        keys('click down click down down click')
        wait_for(lambda: ['playlist', 'index', '1'] in requests, 'second track selected')
        assert ['playlistcontrol', 'cmd:load', 'album_id:42'] in requests
        expect('usb-audio', True, True)
        keys('click back')
        wait_for(lambda: 'rows=2 selected=1 total=0 message=0' in
                 (out / 'boot.log').read_text(errors='replace').split('Key back')[-1]
                 and 'Key back' in (out / 'boot.log').read_text(errors='replace'),
                 'first key after Playing returns to album list')
        keys('home down down down down down down click')
        wait_for(lambda: any(c[0] == 'playlists' for c in requests), 'Playlists')
        keys('now')
        expect('usb-audio', True, True)
        keys('click')
        expect('usb-audio', True, True, True)
        # A listening socket alone lets the player reconnect immediately.
        slim.close()
    expect('usb-audio', False)
    keys('check')
    expect('radio', False)
    keys('back')
    wait_for(lambda: 'ADC direct preset=3' in (out / 'boot.log').read_text(errors='replace'),
             'preset 3 restored after disconnect')
    with bench['listen'](3483) as slim, connect():
        expect('radio', True)
        keys('check check click')
        expect('usb-audio', True, True, True)
        keys('check')
        expect('radio', True)


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--lab', type=Path, default=Path('/mnt/d/muse-s3-emulation'))
    parser.add_argument('--output-dir', type=Path, default=bench['ROOT'] / 'build/bench/browser')
    parser.add_argument('--panel', action='store_true')
    args = parser.parse_args()
    out, lab = args.output_dir, args.lab
    if args.panel:
        with (out / 'buttons').open() as keys:
            panel(lab, keys)
        return
    out.mkdir(parents=True, exist_ok=True)
    (out / 'buttons').write_text('')
    bench['fixture'](out, lab)
    for command in ('link set lo up', 'tuntap add dev muse-lab mode tap',
                    'addr add 10.89.0.1/24 dev muse-lab', 'link set muse-lab up'):
        subprocess.run(['ip', *command.split()], check=True)
    with (ThreadingHTTPServer((bench['HOST'], 9001), Rpc) as http,
          bench['listen'](3483) as slim, bench['listen'](3483, socket.SOCK_DGRAM) as udp,
          (out / 'boot.log').open('wb') as log):
        threading.Thread(target=http.serve_forever, daemon=True).start()
        emulator = lab / 'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu'
        proc = subprocess.Popen([str(emulator), '--chip', 'esp32s3', '--firmware', str(out / 'flash.bin'),
                                 '--psram-size', '8M', '--i2c-dev', '0:0x10', '--net',
                                 'tap,ifname=muse-lab,net=10.89.0.0/24', '--wifi-auth', 'wpa2-psk',
                                 '--wifi-fw-ap-password', 'museradio', '--cosim-tcp', '127.0.0.1:5604',
                                 '--batch-size', '50000', '--timeout', '200s'],
                                stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        buttons = None
        try:
            udp.recvfrom(1024)
            buttons = subprocess.Popen([sys.executable, __file__, *sys.argv[1:], '--panel'],
                                       stdout=log, stderr=subprocess.STDOUT)
            _, addr = udp.recvfrom(1024)
            exercise(udp, slim, addr, out)
        finally:
            http.shutdown()
            if proc.poll() is None:
                proc.send_signal(signal.SIGINT)
            proc.wait(timeout=15)
            if buttons:
                buttons.wait(timeout=8)


if __name__ == '__main__':
    main()
