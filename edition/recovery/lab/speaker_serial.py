"""Exercise the actual serial RPC handler with a local HTTP bridge to esp-emu.

Run with speaker_sim.py in its isolated network namespace. The host shims supply
the ESP heap, socket headers and inline execution. The unrelated /commands.json
parser is stubbed out. This test does not emulate TinyUSB or USB enumeration.
"""
import ctypes as ct
import json
from pathlib import Path
import socket
import socketserver
import subprocess
import tempfile
import threading
from contextlib import contextmanager


def build(root, directory):
    host = Path(directory)
    for name in ('freertos/FreeRTOS.h', 'freertos/task.h', 'esp_heap_caps.h',
                 'lwip/sockets.h', 'cJSON.h'):
        path = host / name
        path.parent.mkdir(exist_ok=True)
        path.touch()
    (host / 'shim.h').write_text("""
#include <stdlib.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <unistd.h>
#define heap_caps_malloc(n,caps) malloc(n)
typedef void cJSON;
#define cJSON_ParseWithLength(a,b) NULL
#define cJSON_GetStringValue(a) NULL
#define cJSON_Delete(a) ((void)(a))
""")
    so = host / 'serial.so'
    subprocess.run(['cc', '-shared', '-fPIC', '-std=c11', '-D_GNU_SOURCE',
                    '-DENABLE_MUSE_LMS=1', '-DRASPIAUDIO_SERIAL_INLINE=1',
                    '-I', host, '-include', host / 'shim.h', root / 'serial_settings.c',
                    '-o', so], check=True)
    lib = ct.CDLL(str(so))
    return lib.serial_settings_handle


def send(handle, port, value, profile=b'muse-s3', method=1, path=b'/api/speaker'):
    packets = []

    @ct.CFUNCTYPE(None, ct.c_uint8, ct.c_void_p, ct.c_size_t)
    def receive(kind, pointer, size):
        packets.append((kind, ct.string_at(pointer, size)))

    body = f'mode={value}'.encode() if method == 1 else b''
    frames = [b'B\x01\x00' + bytes([method, 1, len(body), 0]) + path]
    if body:
        frames.append(b'W\x01\x00' + body)
    frames.append(b'R\x01\x00')
    for frame in frames:
        rpc = bytes([0x80, len(frame)]) + frame
        handle(rpc, ct.c_size_t(len(rpc)), receive, profile, port)
        assert packets and all(t == 0x84 and v[:2] == b'\x01\x00' for t, v in packets)
        if packets[-1][1][2] == 3:
            raise ValueError(packets[-1][1][3:])
        if frame[:1] != b'R':
            assert packets[-1][1][2] == 0
    assert packets[-1][1][2] == 2
    raw = b''.join(v[3:] for _, v in packets if v[2] == 1)
    headers, data = raw.split(b'\r\n\r\n', 1)
    assert b' 200 ' in headers.splitlines()[0], headers
    return json.loads(data)['ok']


@contextmanager
def bridge(radio):
    class Forward(socketserver.BaseRequestHandler):
        def handle(self):
            self.request.settimeout(8)
            data = b''
            while b'\r\n\r\n' not in data:
                chunk = self.request.recv(4096)
                assert chunk
                data += chunk
            headers, body = data.split(b'\r\n\r\n', 1)
            assert headers.startswith(b'POST /api/speaker HTTP/1.1')
            assert b'X-Muse-Settings: 1' in headers
            # The MCU sends this over loopback. Our host shim crosses a TAP
            # interface instead, so address the emulator by its assigned IP.
            assert b'Host: 127.0.0.1' in headers
            headers = headers.replace(b'Host: 127.0.0.1', b'Host: ' + radio.encode())
            length = int(headers.split(b'Content-Length: ')[1].splitlines()[0])
            while len(body) < length:
                part = self.request.recv(4096)
                assert part
                body += part
            with socket.create_connection((radio, 80), timeout=8) as client:
                client.sendall(headers + b'\r\n\r\n' + body)
                while part := client.recv(4096):
                    self.request.sendall(part)

    source = Path(__file__).resolve().parents[2] / 'common/serial'
    with tempfile.TemporaryDirectory() as tmp, socketserver.ThreadingTCPServer(
            ('127.0.0.1', 0), Forward) as server:
        handle = build(source, tmp)
        port = server.server_address[1]
        threading.Thread(target=server.serve_forever, daemon=True).start()
        try:
            for params in ({'method': 0}, {'method': 2}, {'profile': b'mncast-s31'},
                           {'path': b'/api/speaker-other'}):
                try:
                    send(handle, port, 1, **params)
                except ValueError as exc:
                    assert b'unavailable over USB' in exc.args[0]
                else:
                    raise AssertionError(params)
            yield lambda mode: send(handle, port, mode)
        finally:
            server.shutdown()
