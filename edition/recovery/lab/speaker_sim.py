"""B54 amp mode and LittleFS persistence. Use the same arguments as b41_sim.py.
Run in a fresh directory inside unshare -Urn, with the synthetic Lab FM seed.
"""
import asyncio
from pathlib import Path
import socket
import subprocess
import threading

import b41_sim as bench
from speaker_serial import bridge
from balanced_sim import BALANCED, profile


def stage(index, expect, writes, serial_save):
    cmd = [bench.LAB/'esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu',
           '--chip', 'esp32s3', '--firmware', f'{index}.bin', '--psram-size', '8M',
           '--i2c-dev', '0:0x10', '--net', 'tap,ifname=muse-lab,net=10.89.0.0/24',
           '--wifi-auth', 'wpa2-psk', '--wifi-fw-ap-password', 'museradio',
           '--control-tcp', '127.0.0.1:5564', '--batch-size', '35000', '--timeout', '140s']
    with open(f'{index}.log', 'xb') as log:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        try:
            state = asyncio.run(bench.wait(lambda s: 'dsp' in s, 90))
            assert state['dsp'] == profile(BALANCED),state['dsp']
            print("Boot",index,state["firmware"],state["speaker_mode"])
            assert state['speaker_mode'] == expect
            if index==0:
                page=bench.api('/system')
                assert b'/api/speaker' in page
                for args in ('mode=3','mode=-1','mode=1.5','mode=02','mode=','mode=2&extra=1'):
                    try: bench.api('/api/speaker',args)
                    except AssertionError as e: assert e.args[0]==('/api/speaker',400),e
                    else: raise AssertionError(args)
                assert bench.api()['speaker_mode']==expect
                print('PASS invalid values and unchanged mode')
            for mode in writes:
                assert serial_save(mode)
                assert bench.api()['speaker_mode'] == mode
                assert bench.api('/api/speaker', f'mode={mode}')['ok']
                check = asyncio.run(bench.wait(lambda s: not s['speaker_starting'], 10))
                assert not check['speaker_error']
                assert check['speaker_mode']==mode
                assert check['audio']['volume']==state['audio']['volume']
                assert check['dsp']==state['dsp']
                print("PASS save",mode,check['speaker_pwm'])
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
        with bridge(bench.radio) as serial_save:
            stage(0, 1, [2], serial_save)
            stage(1, 2, [0], serial_save)
            stage(2, 0, [1], serial_save)
            stage(3, 1, [], serial_save)
        print('PASS serial POST and Wi-Fi, default and all settings survive reboot')
    finally:
        server.shutdown()
        server.server_close()
