"""B45/B46 sound API and NVS persistence test. Same four arguments as b41_sim.py.
Run in a fresh directory inside unshare -Urn, with the synthetic Lab FM seed.
"""
import asyncio
from pathlib import Path
import socket
import sys
from hashlib import sha256
from layout import APP
import subprocess
import threading
from urllib.parse import urlencode

import b41_sim as bench

BALANCED = [0, 0, 0, -1, 1, 0, -3, 0, 3, 0]
WARM = [0, 0, 0, 1, 1, 0, -3, -1, 1, 0]
SPEECH = [0, 0, -2, -3, 0, 1, 1, 1, 1, 0]
BYPASS = [0] * 10
CUSTOM = [1, 0, 0, -2, 2, 0, -1, 0, 1, 0]


def profile(bands):
    return {'enabled': bands != BYPASS, 'loudness': False, 'bands': bands}


def save(bands, volume):
    fields = {'enabled': int(bands != BYPASS), 'loudness': 0}
    fields.update({f'b{i}': v for i, v in enumerate(bands)})
    assert bench.api('/api/sound', urlencode(fields))['ok']
    state = bench.api()
    assert state['dsp'] == profile(bands), state['dsp']
    assert state['audio']['volume'] == volume


def replace_player(index, player):
    assert 0x300000 < len(player) <= 0x500000
    assert sha256(player[:-32]).digest() == player[-32:]
    filename = Path(f'{index}.bin')
    memory = filename.read_bytes()
    assert len(memory) == 0x800000
    filename.write_bytes(memory[:APP] + player.ljust(len(memory) - APP, bytes([255])))


def stage(index, expect, writes):
    cmd = [bench.LAB/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu',
           '--chip', 'esp32s3', '--firmware', f'{index}.bin', '--psram-size', '8M',
           '--i2c-dev', '0:0x10', '--net', 'tap,ifname=muse-lab,net=10.89.0.0/24',
           '--wifi-auth', 'wpa2-psk', '--wifi-fw-ap-password', 'museradio',
           '--control-tcp', '127.0.0.1:5564', '--batch-size', '35000', '--timeout', '140s']
    with open(f'{index}.log', 'xb') as log:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        try:
            state = asyncio.run(bench.wait(lambda s: 'dsp' in s, 90))
            assert state['dsp'] == profile(expect), state['dsp']
            print('PASS cold boot', index, state['firmware'], state['dsp'])
            for bands in writes:
                save(bands, state['audio']['volume'])
            if writes:
                target = Path(f'{index+1}.bin').resolve()
                with socket.create_connection(('127.0.0.1', 5564), timeout=15) as conn:
                    conn.sendall(f'read-region 0 0x800000 {target}\n'.encode())
                    reply = conn.recv(512)
                assert target.stat().st_size == 0x800000, reply
        finally:
            proc.terminate()
            proc.wait(timeout=12)


if __name__ == '__main__':
    assert __debug__ and [n for _, n in socket.if_nameindex()] == ['lo']
    bench.image()
    Path('emu.bin').rename('0.bin')
    for args in ('link set lo up', 'tuntap add dev muse-lab mode tap',
                 'addr add 10.89.0.1/24 dev muse-lab', 'link set muse-lab up'):
        subprocess.run(['ip', *args.split()], check=True)
    bench.mp3 = subprocess.check_output(['ffmpeg', '-loglevel', 'error', '-f', 'lavfi',
        '-i', 'sine=frequency=440:duration=5', '-ac', '2', '-b:a', '128k', '-f', 'mp3', '-'])
    server = bench.ThreadingHTTPServer((bench.host, 9000), bench.Handler)
    threading.Thread(target=server.serve_forever, daemon=True).start()
    try:
        if '--from-b45' in sys.argv:
            old = (bench.WEB/'squeezelite-b45.bin').read_bytes()
            new = (bench.BUILD/'firmware.bin').read_bytes()
            assert sha256(old).hexdigest() == '0af3d8cdb6a637705efc93658f708c3c03020a0ed4e86033af7acbe7abbfcebb'
            original = Path('0.bin').read_bytes()
            for index, saved in ((0, BYPASS), (2, CUSTOM)):
                Path(f'{index}.bin').write_bytes(original)
                replace_player(index, old)
                stage(index, BALANCED, [saved])
                replace_player(index + 1, new)
                stage(index + 1, saved, [])
            print('PASS B45 upgrade, explicit bypass and personal EQ survive')
        elif '--from-b44' in sys.argv:
            old = (bench.WEB/'squeezelite-b44.bin').read_bytes()
            new = (bench.BUILD/'firmware.bin').read_bytes()
            assert sha256(old).hexdigest() == '9a2a87938bf0d9b4f4ff9d8b933e01a603be6952befb28fdc8ee2abcfea81cd4'
            original = Path('0.bin').read_bytes()
            for index, saved in ((0, BYPASS), (2, SPEECH)):
                Path(f'{index}.bin').write_bytes(original)
                replace_player(index, old)
                stage(index, BYPASS, [saved])
                replace_player(index + 1, new)
                stage(index + 1, BALANCED if saved == BYPASS else saved, [])
            print('PASS B44 upgrade, stock becomes Balanced and custom curve stays saved')
        else:
            stage(0, BALANCED, [WARM, SPEECH, BALANCED, BYPASS])
            stage(1, BYPASS, [CUSTOM, WARM])
            stage(2, WARM, [])
            print('PASS three profiles, unchanged dial, bypass and edited state retained')
    finally:
        server.shutdown()
        server.server_close()
