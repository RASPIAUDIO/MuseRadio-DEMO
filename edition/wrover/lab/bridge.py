"""Exercise the application UART protocol over the loopback esp-emu endpoint."""
from http.client import HTTPResponse
from io import BytesIO
import json
from pathlib import Path
from queue import Queue
import socket
import struct
from threading import Thread
import time
from urllib.parse import urlencode


class Bridge:
    def __init__(self):
        self.q = Queue()
        self.id = 0
        self.stop = False
        for _ in range(120):
            try:
                self.sock = socket.create_connection(("127.0.0.1", 5605), timeout=1)
                break
            except OSError:
                time.sleep(.05)
        else:
            raise TimeoutError("No emulator UART")
        self.reader = Thread(target=self.monitor, daemon=True)
        self.reader.start()

    def close(self):
        self.stop = True
        self.reader.join(3)
        self.sock.close()

    def monitor(self):
        # Record console messages only, never raw config RPC responses or PINs.
        header = b"IMPROV\x01\x84"
        with Path("uart.log").open("xb", buffering=0) as trace:
            buf = bytearray()
            while not self.stop:
                try:
                    data = self.sock.recv(4096)
                except socket.timeout:
                    continue
                except ConnectionError:
                    break
                if not data:
                    break
                buf.extend(data)
                while len(buf) > len(header):
                    i = buf.find(header)
                    if i < 0:
                        i = len(buf) - len(header)
                    if i:
                        trace.write(buf[:i])
                        del buf[:i]
                        continue
                    size = buf[8] + 10
                    if len(buf) < size:
                        break
                    packet = buf[:size]
                    del buf[:size]
                    if size < 13 or sum(packet[:-1]) & 255 != packet[-1]:
                        self.q.put((0, -1, b""))
                    else:
                        self.q.put((int.from_bytes(packet[9:11], "little"), packet[11], packet[12:-1]))
            if header not in buf:
                trace.write(buf)

    def rpc(self, op, data=b"", expect=0):
        payload = op + struct.pack("<H", self.id) + data
        frame = b"IMPROV" + bytes([1, 3, 2+len(payload), 0x80, len(payload)]) + payload
        self.sock.sendall(b"\n" + frame + bytes([sum(frame) & 255]))
        body = bytearray()
        while True:
            num, kind, fragment = self.q.get(timeout=12)
            if (num, kind) == (self.id, 1):
                body.extend(fragment)
            elif (num, kind) == (self.id, expect):
                return bytes(body) if kind == 2 else fragment
            else:
                raise RuntimeError(("UART frame error", op, num, self.id, kind))

    def http(self, path, status=200, **form):
        return self.http_payload(path, urlencode(form).encode(), status)

    def http_payload(self, path, payload, status=200):
        self.id += 1
        self.rpc(b"B", struct.pack("<BBH", bool(payload), 1, len(payload)) + path.encode())
        for i in range(0, len(payload), 240):
            self.rpc(b"W", payload[i:i+240])
        raw = self.rpc(b"R", expect=2)

        class Response:
            def makefile(self, mode):
                return BytesIO(raw)

        message = HTTPResponse(Response())
        message.begin()
        assert message.status in (status if isinstance(status, tuple) else (status,)), (path, message.status)
        if message.status == 200:
            return message.read()

    def exercise(self, html, level):
        self.id += 1
        assert self.rpc(b"I", expect=4) == b"esp32-wrover"
        assert self.http("/") == html
        state = json.loads(self.http("/status.json"))
        assert state["audio"]["volume"] == level
        assert self.http("/config.json", action="sound", profile=2)
        assert json.loads(self.http("/status.json"))["audio"]["profile"] == 2
        self.http("/config.json", action="sound", profile=state["audio"]["profile"])
        self.http("/config.json", status=409, action="pairing")
        print("PASS UART profile, same page, settings read, sound profile write and restore")
