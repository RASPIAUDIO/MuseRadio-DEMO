"""Exercise a full 4 MiB WROVER image in an isolated ESP-EMU 1.4 namespace.

Run under unshare -Urn. Requires Python 3.11+, esp_idf_nvs_partition_gen,
NumPy, ffmpeg and the esp-emu co-simulation tools. No physical ports.
"""
import argparse
from contextlib import contextmanager, ExitStack
from hashlib import sha256
import http.client
from http.client import HTTPException
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
import json
import os
from pathlib import Path
import re
import socket
import struct
import subprocess
import sys
import threading
import time
from urllib.parse import urlencode
from bridge import Bridge

HOST, RADIO = "10.89.0.1", "10.89.0.2"
SSID, PASSWORD = "raspiaudio-lab", "emulation-only"
RADIO_TONE, LMS_TONE, AAC_TONE = 997, 1543, 1370
LAB = Path("/mnt/d/muse-s3-emulation")


def image(path, board, provision=False, ota_layout=False):
    raw = bytearray(path.read_bytes())
    digest = sha256(raw).hexdigest()
    receipt = path.with_name("bench.json")
    if receipt.exists():
        assert not ota_layout, "use a dedicated OTA image, not a standalone bench directory"
        info = json.loads(receipt.read_text())
        assert info["emulator_only"] and info["board"] == board and info["chip"] == "esp32"
        assert info["virtual_flash_sha256"] == digest
        assert info["application_offset"] == 0x10000
        assert sha256(raw[0x10000:0x10000+info["application_bytes"]]).hexdigest() == info["application_sha256"]
    # Never overwrite the input image or bring an existing user's NVS online.
    assert len(raw) == 0x400000 and raw[0x1000] == raw[0x10000] == 0xe9
    assert raw[0x1000c:0x1000e] == b"\x00\x00", "not a classic ESP32 application"
    if ota_layout:
        app = raw[0xc0000:]
        assert b"https://10.89.0.1:8443/livemeta/pull/" in app and app[0] == 0xe9
        assert app[12:14] == b"\x00\x00"
        version = int(re.search(rb"mwota:mangacast-wrover:([0-9]+)\0", app)[1])
    else:
        version=info.get('version',64) if receipt.exists() else 64
    assert (board + "\0").encode() in raw[0x10000:] and f"2.0-squeezelite-b{version}-wrover".encode() in raw
    assert raw[0x9000:0xd000] == b"\xff" * 0x4000, "use a lab image with empty NVS"
    partitions = [struct.unpack_from("<HBBII", raw, 0x8000+n*32) for n in range(5 if ota_layout else 3)]
    assert (0x50aa, 1, 2, 0x9000, 0x4000) in partitions
    if ota_layout:
        assert (0x50aa, 0, 0, 0x10000, 0xb0000) in partitions
        assert (0x50aa, 1, 0, 0xd000, 0x2000) in partitions
        assert (0x50aa, 0, 16, 0xc0000, 0x340000) in partitions
    else:
        assert (0x50aa, 0, 0, 0x10000, 0x3f0000) in partitions
    print("Image SHA-256", digest)
    Path("image.sha256").write_text(digest + "\n")
    if provision:
        Path("test.bin").write_bytes(raw)
        return
    prefs = dict(ssid=SSID, **{"pass": PASSWORD}, name0="Lab", url0=f"http://{HOST}:9000/lab.mp3")
    # ESP-EMU lacks a Classic BT controller. Test the B70 opt-out here.
    # Host callbacks and the physical board cover automatic pairing.
    optout = "bt_auto,data,u8,0\n" if board=="mangacast-wrover" and version>=70 else ""
    Path("nvs.csv").write_text("key,type,encoding,value\nmw64,namespace,,\n" + optout +
                               "".join(f"{key},data,string,{val}\n" for key, val in prefs.items()))
    subprocess.run([sys.executable, "-m", "esp_idf_nvs_partition_gen", "generate",
                    "nvs.csv", "nvs.bin", "0x4000"], stdout=subprocess.DEVNULL, check=True)
    seed = Path("nvs.bin").read_bytes()
    assert len(seed) == 0x4000
    raw[0x9000:0xd000] = seed
    Path("test.bin").write_bytes(raw)


def api(path="/api/system", expected=200, **form):
    conn = http.client.HTTPConnection(RADIO, timeout=12)
    try:
        conn.request("POST" if form else "GET", path, urlencode(form) if form else None,
                     {"X-Muse-Settings": "1", "Content-Type": "application/x-www-form-urlencoded"})
        res = conn.getresponse()
        payload = res.read()
        assert res.status == expected, (path, res.status)
        return json.loads(payload) if path == "/api/system" else payload
    finally:
        conn.close()


def tone(hz, *, aac=False):
    codec = ["-c:a", "aac", "-f", "adts"] if aac else ["-write_xing", "0", "-id3v2_version", "0", "-f", "mp3"]
    return subprocess.check_output([
        "ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i",
        f"sine=frequency={hz}:sample_rate={48000 if aac else 44100}:duration=5", "-ac", "2",
        "-b:a", "128k", *codec, "-"
    ])


def receiver_info():
    """Fetch the actual AirPlay 2 receiver description before streaming."""
    import plistlib
    with socket.create_connection((RADIO, 7000), timeout=12) as sock:
        sock.sendall(f"GET /info RTSP/1.0\r\nHost: {RADIO}\r\nCSeq: 1\r\n\r\n".encode())
        with sock.makefile("rb") as stream:
            assert stream.readline().startswith(b"RTSP/1.0 200")
            headers = http.client.parse_headers(stream)
            size = int(headers["Content-Length"])
            assert 0 < size < 4096
            info = plistlib.loads(stream.read(size))
            assert isinstance(info, dict) and info
    print("PASS AirPlay 2 binary receiver description")


class LabHTTP(BaseHTTPRequestHandler):
    def log_message(self, *args):
        pass

    def do_GET(self):
        path = self.path.partition("?")[0]
        if path not in self.server.audio:
            self.send_error(404)
            return
        self.server.requests.append(path)
        mp3 = self.server.audio[path]
        live = path != "/lms.mp3"
        self.send_response(200)
        self.send_header("Content-Type", "audio/aac" if path.endswith(".aac") else "audio/mpeg")
        # Exercise the on-air title on one endless stream only. Align the
        # loop to 2 KiB intervals so codec frames can cross an ICY boundary.
        icy = self.server.icy and path == "/lab.mp3"
        if icy:
            self.send_header("icy-metaint", "2048")
            self.send_header("icy-name", "Local station")
        if not live:
            self.send_header("Content-Length", str(len(mp3) * 10))
        self.end_headers()
        try:
            carry = b""
            for _ in range(1000 if live else 10):
                if icy:
                    chunk = carry + mp3
                    stop = len(chunk) // 2048 * 2048
                    carry = chunk[stop:]
                    for i in range(0, stop, 2048):
                        tag = b"StreamTitle='B64 - Stereo test';" if i == 0 else b""
                        blocks = (len(tag) + 15) // 16
                        self.wfile.write(chunk[i:i+2048] + bytes([blocks]) + tag.ljust(16 * blocks, b'\0'))
                        time.sleep(.025)
                    continue
                for i in range(0, len(mp3), 2048):
                    self.wfile.write(mp3[i:i+2048])
                    time.sleep(.025)
        except OSError:
            pass

    def do_POST(self):
        self.rfile.read(int(self.headers.get("Content-Length", "0")))
        data = b'{"id":1,"result":{"current_title":"Lab LMS","playlist_loop":[{"title":"Test"}]}}'
        self.send_response(200)
        self.send_header("Content-Type", "application/json")
        self.send_header("Content-Length", str(len(data)))
        self.end_headers()
        self.wfile.write(data)


def worker(job):
    thread = threading.Thread(target=job, daemon=True)
    thread.start()
    return thread


class Slim:
    peer = None

    def __init__(self):
        self.udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
        self.udp.bind(("", 3483))
        self.tcp = socket.create_server((HOST, 3483))
        worker(self.discover)
        worker(self.listen)

    def discover(self):
        while True:
            data, addr = self.udp.recvfrom(1024)
            if data.startswith(b"eJSON"):
                self.udp.sendto(b"EJSON\x049000CLIP\x049090", addr)

    def listen(self):
        while True:
            with self.tcp.accept()[0] as player:
                try:
                    if player.recv(4, socket.MSG_WAITALL) != b"HELO":
                        continue
                    self.peer = player
                    while player.recv(4096):
                        pass
                except OSError:
                    pass
                finally:
                    self.peer = None

    def send(self, packet):
        self.peer.sendall(struct.pack(">H", len(packet)) + packet)

    def gain(self, q16):
        self.send(b"audg" + struct.pack(">IIBBII", 0, 0, 1, 0, q16, q16))

    def play(self):
        self.send(b"aude\x01\x01")
        # Two Q16 gains, -12 dB. The Muse mixer maps this to level 76.
        self.gain(16384)
        self.send(b"strms1m????" + bytes([16, 0, 0, 48, 0, 10, 0]) +
                  struct.pack(">IHI", 0, 9000, 0) +
                  b"GET /lms.mp3 HTTP/1.0\r\nHost: lab\r\n\r\n")


def check_ota_audio(tls, assets, count, spacing, pins, bridge, wait):
    from github_server import GitHubServer
    counters = ("buffer_events", "radio_missing_buffers", "short_writes")
    with GitHubServer(tls, assets, target="ota") as srv:
        srv.tracks = True
        overlaps = 0
        started = time.monotonic()
        before = api()
        assert before["update"]["state"] == "idle", before["update"]
        assert before["audio"]["output_rate"] == 48000
        for index in range(count):
            # First check sets the simulated clock. On later checks hold a
            # metadata response until after the update has been requested.
            if index:
                time.sleep(spacing)
                srv.release_track.clear()
                srv.overlap.clear()
                srv.hold_next.set()
                assert srv.in_track.wait(25), api().get("track_status")
            mark = pins.mark()
            path = len(srv.requests)
            send = bridge.http if index % 2 else api
            try:
                send("/config.json", action="update-check")
                if index:
                    overlaps += int(srv.overlap.wait(1.5))
                    assert srv.in_track.is_set(), "metadata fixture timed out"
            finally:
                srv.release_track.set()
            after = wait(lambda s: s["update"]["state"] != "checking", 65)
            assert after["update"]["state"] == "current", after["update"]
            assert len(srv.requests) == path + 2 and all(
                u.split("?")[0].endswith("mangacast-wrover.ota") for u in srv.requests[path:])
            pins.check_tone(mark, AAC_TONE, "ota-" + str(index), expected_rate=48000)
            after = api()
            assert after["audio"]["station"] == "Lab AAC"
            # A steady test tone can leave every OLED pixel unchanged.
            assert after["oled"] and after["spectrum_peak"] > 0
            delta = [after["audio"][k] - before["audio"][k] for k in counters]
            print("OTA", index + 1, "USB" if index % 2 else "Wi-Fi",
                  "current, gaps/lost/short", delta, "max interval",
                  after["audio"]["radio_max_interval_ms"], "ms, RAM", after["lms"]["ram"])
            assert delta == [0, 0, 0], after["audio"]
            if index:
                assert after["audio"]["title"] == "Test" and after["audio"]["artist"] == "Band"
            before = after
        print("OTA playback elapsed", round(time.monotonic()-started, 1),
              "s, concurrent HTTPS connections", overlaps, "of", count-1)
        assert not overlaps, "OTA started before the track response was released"

        # The HTTPS slot must be released on transport and validation failures.
        for mode, expected, message in (("forbidden", "error", "GitHub download failed."),
                                        ("corrupt", "error", "Untrusted update"),
                                        ("ok", "current", "")):
            srv.mode = mode
            mark = pins.mark()
            api("/config.json", action="update-check")
            result = wait(lambda s: s["update"]["state"] != "checking", 65)
            update = result["update"]
            assert update["state"] == expected and message in update["error"], update
            after = wait(lambda s: s["track_polls"] > result["track_polls"]
                         and s["track_status"] == 200 and s["audio"]["title"] == "Test", 25)
            assert all(after["audio"][k] == before["audio"][k] for k in counters)
            pins.check_tone(mark, AAC_TONE, "retry-" + mode, expected_rate=48000)
            print("PASS OTA", mode, expected, "with metadata and AAC playback")



def check(proc, pins, bridge, http, slim, sendspin, airplay, multiroom, lms_cycles, radio_cycles=1,
          memory_probe_mib=None, ota=None, ptp_dropout=False, meter=False, bt_airplay=False, airplay_to_sendspin=False, ptp_no_lock=False):
    def wait(predicate, seconds=35):
        deadline = time.monotonic() + seconds
        state = {}
        while time.monotonic() < deadline:
            if proc.poll() is not None or pins.failure:
                raise RuntimeError(("ESP-EMU failed", proc.returncode, pins.failure))
            try:
                state = api()
                if predicate(state):
                    return state
            except (OSError, HTTPException):
                pass
            time.sleep(.45)
        raise AssertionError((state.get("audio"), state.get("lms"), http.requests, pins.mark()))

    def radio(state):
        s = state["audio"]
        return s["source"] == "radio" and s["station"] == "Lab" and not s["stopped"]

    first = wait(lambda s: radio(s) and "/lab.mp3" in http.requests, 110)
    assert first["model"] == ("Muse Proto" if pins.proto else "Muse Luxe" if pins.luxe else "MnCast")
    assert first["network"]["connected"] and first["network"]["ip"] == RADIO
    assert first["codec_ready"] and first["oled"] == pins.mncast
    luxe_led = (pins.luxe or pins.mncast) and "led" in first
    def check_luxe_led(name, rgb):
        if not luxe_led:
            return
        state = wait(lambda s: s["led_state"] == name, 5)
        assert state["led_ready"] and state["led_rgb"] == rgb, (name, state["led_ready"], state["led_rgb"])
        print("PASS",first["model"],"LED", name, hex(rgb))
    assert len(first["presets"]) == 18 and first["audio"]["preset"] == 0
    Path("system.json").write_text(json.dumps(first, indent=2))
    if memory_probe_mib is not None:
        mem = first["memory_probe"]
        print("Memory probe", mem)
        assert mem["flash_physical"] == 4 * 1024**2
        assert mem["psram_physical"] == memory_probe_mib * 1024**2
        assert mem["reserved_window"] == 32768
        assert mem["high_pages"] == ("verified" if memory_probe_mib == 8 else "no-extra-pages")
        assert mem["himem_free"] == (memory_probe_mib - 4) * 1024**2 + 32768
        for pool in ("psram_heap", "internal", "dma"):
            p = mem[pool]
            assert 0 < p["largest"] <= p["free"] <= p["total"]
            assert 0 <= p["low_water"] <= p["free"]
        print("PASS MnCast probe", memory_probe_mib, "MiB")
    print("PASS virtual Wi-Fi, MP3 request, GET /api/system", first["firmware"], first["audio"])
    pins.check_tone({}, RADIO_TONE, "radio")
    pins.check_board()
    if "bluetooth" in first:
        bt = first["bluetooth"]
        assert bt["state"] == "Off" and not bt["connected"] and not bt["avrcp"]
        assert bt["rate"] == bt["drops"] == 0
        if "automatic" in bt:
            assert not bt["automatic"]
        for cmd in ("play", "prev", "next", "pause", "unknown"):
            api("/config.json", expected=400, action="bluetooth", command=cmd)
        assert api()["bluetooth"]["state"] == "Off"
        print("PASS Bluetooth private boot, disconnected controls rejected")
        print("Radio RAM at startup", first["lms"]["ram"], "PSRAM", first["lms"]["psram"])
    rev = re.search(r"-b(\d+)-", first["firmware"])
    spectrum = pins.mncast and rev and int(rev[1]) >= 67
    def check_spectrum(playing):
        # Last three pages of the actual SH1106, below the separator.
        end = time.monotonic() + 5
        while time.monotonic() < end:
            if any(pins.display[5*128:]) == playing:
                print("PASS SH1106 spectrum", "visible" if playing else "clear")
                return
            time.sleep(.1)
        raise AssertionError(f"Unexpected spectrum pixels, playing={playing}")
    if spectrum:
        check_spectrum(True)
        if "spectrum_frames" in first:
            wait(lambda s: s["oled"] and s["spectrum_frames"]>0 and s["spectrum_peak"] in (9,10,11))
    if http.icy:
        if spectrum:
            wait(lambda s: radio(s) and s["audio"]["title"]=="Stereo test" and s["audio"]["artist"]=="B64")
            time.sleep(.25)
        else:
            wait(lambda s: radio(s) and s["audio"]["title"] == "B64 - Stereo test")
        pins.save_screen("icy")
        print("PASS separate station and ICY title fields")
    html = api("/")
    assert html, "missing setup page"
    api("/api/sound", volume=36)
    wait(lambda s: s["audio"]["volume"] == 36)
    if pins.proto:
        api("/api/sound", volume=38)
    else:
        pins.louder()
    current = wait(lambda s: s["audio"]["volume"] > 36)
    level = current["audio"]["volume"]
    print("PASS HTTP volume" if pins.proto else "PASS HTTP volume and GPIO volume", level)
    if pins.luxe:
        pins.jack(True)
        pins.jack(False)
        print("PASS jack insert/removal and amp mute/unmute")
    else:
        if pins.mncast:
            pins.commands.put("remote")
            level = wait(lambda s: s["audio"]["volume"] > level)["audio"]["volume"]
            print("PASS Squeezebox VOL+ via NEC pulses", level)
        api("/api/sound", volume=0)
        wait(lambda s: s["audio"]["volume"] == 0)
        if pins.proto:
            pins.check_amp(False)
        pins.check_mute(pins.mark())
        if spectrum:
            check_spectrum(False)
            pins.save_screen("muted")
            if "spectrum_frames" in first:
                silent_frames = wait(lambda s: s["spectrum_peak"] == 0)["spectrum_frames"]
        api("/api/sound", volume=level)
        pins.check_tone(pins.mark(), RADIO_TONE, "unmute")
        if spectrum:
            check_spectrum(True)
            if "spectrum_frames" in first:
                wait(lambda s: s["spectrum_frames"] > silent_frames and s["spectrum_peak"] > 0)
                print("PASS spectrum telemetry follows OLED output across mute and resume")
        if pins.proto:
            pins.check_amp(True)
    pins.click()
    wait(lambda s: s["audio"]["stopped"])
    check_luxe_led("idle", 0)
    if pins.proto:
        pins.check_amp(False)
    starts = len(http.requests)
    mark = pins.mark()
    pins.click()
    wait(lambda s: radio(s) and len(http.requests) > starts)
    pins.check_tone(mark, RADIO_TONE, "resume")
    if pins.proto:
        pins.check_amp(True)
    print("PASS pause and resume with GPIO", pins.switch)
    wait(lambda s: s["airplay2_running"])
    receiver_info()
    bridge.exercise(html, level)
    if luxe_led:
        assert first["led"] == 10
        check_luxe_led("radio", 0x001a00)
        api("/api/sound", led=0)
        wait(lambda s: s["led"] == 0 and s["led_rgb"] == 0)
        bridge.http("/config.json", action="sound", led=100)
        wait(lambda s: s["led"] == 100 and s["led_rgb"] == 0x00ff00)
        api("/api/sound", expected=400, led=101)
        api("/api/sound", expected=400, led=0, volume=10)
        assert api()["audio"]["volume"] == level
        bridge.http("/config.json", action="sound", led=10)
        wait(lambda s: s["led"] == 10 and s["led_rgb"] == 0x001a00)
        print("PASS",first["model"],"LED brightness via HTTP and UART, 0/100/10, invalid input rejected")
    def check_bt_playout(mark, tone, name, rate):
        state = wait(lambda s: s["bluetooth"]["playing"] and s["audio"]["receiving"])
        start = state["bluetooth"]
        pins.check_tone(mark, tone, name, expected_rate=rate, seconds=2)
        end = api()["bluetooth"]
        assert end["playing"] and not end["blocked"]
        if "dma_missed" in start:
            assert end["output_frames"] > start["output_frames"]
            for key in ("dma_gaps", "dma_missed", "drops", "stale"):
                assert end[key] == start[key], (name, key, start[key], end[key])
            print("PASS Bluetooth output continuity", name, end["output_frames"]-start["output_frames"], "frames")
    if bt_airplay:
        # Compare an identical 48 kHz payload from radio and from AirPlay.
        saved = api()["audio"]["volume"]
        mark = pins.mark()
        bridge.http("/config.json", action="bluetooth", command="lab48")
        check_bt_playout(mark, 1200, "bt-over-radio", 48000)
        bridge.http("/config.json", action="bluetooth", command="lab-end")
        wait(lambda s: radio(s) and s["audio"]["volume"] == saved)
        pins.check_tone(pins.mark(), RADIO_TONE, "after-bt-radio")
    if ota and "bluetooth" in first:
        # Only the disposable TLS fixture contains the injected PCM callback.
        for command, hz, sample_rate, title in (("lab44", 918.75, 44100, "Lab 44"),
                                                 ("lab48", 1200, 48000, "Lab 48")):
            saved = api()["audio"]["volume"]
            mark = pins.mark()
            bridge.http("/config.json", action="bluetooth", command=command)
            playing = wait(lambda s: s["audio"]["source"] == "bluetooth"
                           and s["audio"]["title"] == title and s["audio"]["volume"] == 25)
            assert playing["bluetooth"]["rate"] == sample_rate
            assert playing["audio"]["artist"] == "MnCast" and playing["audio"]["codec"] == "SBC"
            assert playing["led_state"] == "bluetooth"
            pins.check_tone(mark, hz, command, expected_rate=sample_rate)
            assert not api()["bluetooth"]["drops"]
            # The sender does not send a new absolute volume after suspend.
            for target in (25, 28, 0):
                if target != 25:
                    api("/api/sound", volume=target)
                wait(lambda s: s["audio"]["source"]=="bluetooth" and s["audio"]["volume"]==target)
                bridge.http("/config.json", action="bluetooth", command="lab-pause")
                wait(lambda s: radio(s) and s["audio"]["volume"] == saved)
                bridge.http("/config.json", action="bluetooth", command="lab-resume")
                resumed = wait(lambda s: s["audio"]["source"]=="bluetooth" and s["audio"]["receiving"])
                assert resumed["audio"]["volume"] == target and resumed["bluetooth"]["connected"]
                if target:
                    pins.check_tone(pins.mark(), hz, "resume-bt-" + command + str(target), expected_rate=sample_rate)
                else:
                    pins.check_mute(pins.mark())
                print("PASS Bluetooth pause and resume without new AVRCP command", sample_rate, target)
            if sample_rate == 44100:
                pins.click()
                wait(radio)
            api("/config.json", action="bluetooth", command="lab-end")
            wait(lambda s: radio(s) and s["audio"]["volume"] == saved)
            pins.check_tone(pins.mark(), RADIO_TONE, "after-" + command)
            print("PASS injected PCM, title, artist, absolute volume and radio return", sample_rate)
    if getattr(pins, "phrases", None) is not None:
        assert first["voice"]["mode"] == 0 and not first["voice"]["capture"]
        api("/config.json", expected=403, action="voice", mode=2)
        def mode(value):
            bridge.http("/config.json", action="voice", mode=value)
            return wait(lambda s: s["voice"]["mode"] == value)["voice"]
        assert not mode(1)["capture"]
        pins.commands.put([(4, 0, False)])
        ptt = wait(lambda s: s["voice"]["blocks"] > 4)
        print("PTT", ptt["voice"], "RX", pins.rx)
        assert ptt["voice"]["capture"] and ptt["voice"]["slot"] == pins.slot
        pins.save_screen("push")
        assert ptt["voice"]["peak"] > 1000 and radio(ptt)
        pins.commands.put([(4, 0, True)])
        end = wait(lambda s: not s["voice"]["capture"])
        assert radio(end)
        print("PASS push, input slot", pins.slot, "release without pausing")
        bridge.http("/config.json", status=400, action="voice", mode=3)
        if "probe" in end["voice"]:
            api("/config.json", expected=403, action="voice", mode=4)
            bridge.http("/config.json", action="voice", mode=4)
            held = wait(lambda s: s["voice"]["blocks"] > end["voice"]["blocks"] + 20)
            assert held["voice"]["capture"] and held["voice"]["mode"] == 1
            assert held["voice"]["presses"] == end["voice"]["presses"] + 1
            released = wait(lambda s: not s["voice"]["capture"])
            assert radio(released) and released["voice"]["blocks"] > held["voice"]["blocks"]
            end = wait(lambda s: s["voice"]["mode"] == 0)
            assert end["voice"]["blocks"] == released["voice"]["blocks"] and radio(end)
            print("PASS timed USB bench press, release and automatic disarm", end["voice"])
        if first["voice"].get("wake_supported", True) is False:
            bridge.http("/config.json", status=400, action="voice", mode=2)
            assert not mode(0)["capture"] and radio(api())
            print("PASS push-to-talk only, unsupported wake command rejected")
        else:
            pins.silent = True
            mode(2)
            quiet = wait(lambda s: s["voice"]["blocks"] > end["voice"]["blocks"] + 110)
            assert not quiet["voice"]["hits"] and not quiet["voice"]["fault"]
            if quiet["voice"].get("rev",0) >= 2:
                assert not quiet["voice"]["inference"] and quiet["voice"]["sent"] == 0
                assert not quiet["voice"]["drops"]
                print("PASS silent input skips wake inference",quiet["voice"])
            pins.silent = False
            pins.speak = True
            try:
                hit = wait(lambda s: s["voice"]["hits"] or s["voice"]["fault"], 65)
            finally:
                pins.speak = False
                print("Wake diagnostics", api()["voice"], "RX", pins.rx)
            assert hit["voice"]["hits"] and not hit["voice"]["fault"] and radio(hit)
            assert not hit["voice"]["drops"]
            time.sleep(.28)
            pins.save_screen("wake")
            Path("wake-mp3.json").write_text(json.dumps(hit, indent=2))
            print("PASS synthetic Hey Jarvis", hit["voice"], "RAM", hit["lms"]["ram"], "PSRAM", hit["lms"]["psram"])
    elif getattr(pins, "mncast", False) and first.get("optical_active") and "voice" in first:
        bridge.http("/config.json", status=400, action="voice", mode=2)
        assert not api()["voice"]["capture"]
        print("PASS microphone opt-in rejected during optical output")
    if hasattr(pins, "check_settings"):
        pins.check_settings(api, bridge)
    api("/config.json", expected=403, action="pairing")
    api("/radio/save", preset=1, name="Lab AAC", url=f"http://{HOST}:9000/second.aac")
    for cycle in range(radio_cycles):
        mark = pins.mark()
        starts = http.requests.count("/second.aac")
        if pins.proto:
            pins.next_preset()
        else:
            api("/radio/pick", preset=1)
        wait(lambda s: s["audio"]["station"] == "Lab AAC" and http.requests.count("/second.aac") > starts)
        suffix = f"-{cycle+1}" if cycle else ""
        pins.check_tone(mark, AAC_TONE, "aac" + suffix, expected_rate=48000)
        if ota and cycle == 0:
            check_ota_audio(*ota, pins, bridge, wait)
        if pins.phrases is not None and first["voice"].get("wake_supported", True) and cycle == 0:
            baseline = api()["voice"]
            assert baseline["mode"] == 2 and not baseline["fault"]
            pins.speak = True
            try:
                again = wait(lambda s: s["voice"]["hits"] > baseline["hits"] or s["voice"]["fault"], 60)
            finally:
                pins.speak = False
            assert not again["voice"]["fault"] and not again["voice"]["drops"]
            assert again["audio"]["output_rate"] == 48000
            assert again["audio"]["receiving"]
            for state in (hit,again):
                for key in ("buffer_events","radio_missing_buffers","short_writes"):
                    assert not state["audio"][key], state["audio"]
            Path("wake-aac.json").write_text(json.dumps(again, indent=2))
            print("PASS synthetic Hey Jarvis on AAC after rate change", again["voice"], "RAM", again["lms"]["ram"], "PSRAM", again["lms"]["psram"])
            assert not mode(0)["capture"]
            before = api()["voice"]["blocks"]
            time.sleep(.5)
            assert before == api()["voice"]["blocks"]
            print("PASS USB disarm")
        api("/radio/pick", preset=0)
        wait(radio)
        pins.check_tone(pins.mark(), RADIO_TONE, "mp3" + suffix)
        print("PASS 18 presets, HTTP save, 48 kHz AAC and 44.1 kHz MP3 switch", cycle + 1)
        if radio_cycles > 1:
            stats = api()["lms"]
            print("After radio cycle", cycle + 1, "RAM", stats["ram"], "PSRAM", stats["psram"])
    for cycle in range(lms_cycles if slim else 0):
        wait(lambda s: slim.peer and s["lms"]["connected"])
        mark = pins.mark()
        requests = http.requests.count("/lms.mp3")
        slim.play()
        wait(lambda s: s["audio"]["source"] == "squeezelite" and
             http.requests.count("/lms.mp3") > requests)
        sample = wait(lambda s: s["audio"]["volume"] == 76 and s["audio"]["receiving"])
        print("LMS volume", sample["audio"]["volume"], "pass", cycle + 1)
        Path("lms.json").write_text(json.dumps(sample, indent=2))
        check_luxe_led("lms", 0x001a1a)
        pins.check_tone(mark, LMS_TONE, "lms")
        if lms_cycles > 1:
            slim.gain(0)
            wait(lambda s: s["audio"]["volume"] == 0)
            pins.check_mute(pins.mark())
            slim.gain(16384)
            wait(lambda s: s["audio"]["volume"] == 76)
            pins.check_tone(pins.mark(), LMS_TONE, "lms-resumed")
        mark = pins.mark()
        slim.send(b"strmq" + bytes(23))
        wait(lambda s: radio(s) and s["audio"]["volume"] == level)
        pins.check_tone(mark, RADIO_TONE, "restored")
        print("PASS LMS handoff, automatic radio and local volume restoration")
    if multiroom or sendspin:
        wait(lambda s: s["sendspin"]["running"])
    if multiroom:
        import asyncio
        from sendspin import guest
        asyncio.run(guest(HOST, RADIO, api, wait))
    @contextmanager
    def airplay_session():
        mark = pins.mark()
        clock = os.memfd_create("guest-ns")
        def update():
            os.pwrite(clock, struct.pack("<Q", pins.bus.now), 0)
        done = threading.Event()
        def pace_sender():
            while not done.wait(.002):
                update()
        update()
        timer = worker(pace_sender)
        sender = None
        try:
            cmd = [airplay, "-B", Path(__file__).with_name("airplay.py"), str(clock)]
            if ptp_dropout or ptp_no_lock:
                cmd.append("--ptp-dropout")
            if ptp_no_lock:
                cmd.append("--ptp-no-lock")
            if meter or airplay_to_sendspin:
                cmd.append("--meter")
            sender = subprocess.Popen(cmd, pass_fds=(clock,))
            wait(lambda s: s["audio"]["source"] == "airplay" or sender.poll() is not None, 80)
            assert sender.poll() is None, "AirPlay sender exited before playback"
            check_luxe_led("airplay", 0x00061a)
            yield clock, sender, mark
            assert sender.wait(timeout=115 if meter or airplay_to_sendspin else 55) == 0
        finally:
            done.set()
            timer.join()
            os.close(clock)
            if sender is not None and sender.poll() is None:
                sender.terminate()
                sender.wait(timeout=5)

    if sendspin:
        import asyncio
        from sendspin import exercise
        with ExitStack() as stack:
            def play_first():
                clock, sender, mark = stack.enter_context(airplay_session())
                pins.check_tone(mark, 830, "airplay-first", timeout=65, seconds=2)
                def allow_teardown():
                    assert sender.poll() is None and api()["audio"]["source"] == "airplay"
                    os.pwrite(clock, b"T", 8)
                return allow_teardown
            asyncio.run(exercise(HOST, RADIO, pins, bridge, api, wait,
                                 play_first if airplay_to_sendspin else None))
        mark = pins.mark()
        wait(radio)
        pins.check_tone(mark, RADIO_TONE, "back")
        print("PASS Sendspin handoff and radio restoration")
    if airplay and not airplay_to_sendspin:
        with airplay_session() as (clock, sender, mark):
            if ptp_no_lock:
                # The sender keeps feeding packets, but only another PTP master
                # is visible. Do not play against that unrelated timebase.
                first_rx = wait(lambda s: s.get("airplay", {}).get("received", 0) > 40, 60)
                assert first_rx["airplay"]["played"] == 0
                os.pwrite(clock, b"T", 8)
                later = wait(lambda s: s.get("airplay", {}).get("received", 0) > 1000, 110)
                assert later["airplay"]["played"] == 0 and sender.poll() is None
                wait(radio, 100)
                print("PASS unrenderable AirPlay released with incoming RTP and no clock lock")
            elif ptp_dropout:
                def progress(phase, after):
                    def reached(s):
                        a = s.get("airplay", {})
                        return a.get("sync") == phase and a.get("played", 0) > after
                    state = wait(reached, 75)["airplay"]
                    print(phase, state)
                    return state["played"]
                started = progress("PTP locked", 0)
                held = progress("PTP holdover", started)
                progress("PTP locked", held)
                pins.check_tone(mark, 830, "airplay-ptp", timeout=70, seconds=18)
            elif meter:
                pins.check_tone(mark, 830, "airplay", timeout=65, seconds=2)
                first_sample = api()
                start = pins.bus.now
                before = bytes(pins.display[512:])
                pixels = 0
                end = time.monotonic() + 55
                while pins.bus.now - start < 4_000_000_000:
                    assert time.monotonic() < end and sender.poll() is None
                    time.sleep(.015)
                    bitmap = bytes(pins.display[512:])
                    if bitmap != before:
                        pixels += 1
                        before = bitmap
                after = api()
                seconds = (pins.bus.now - start) / 1e9
                rate = (after["spectrum_analyses"] - first_sample["spectrum_analyses"]) / seconds
                fps = (after["spectrum_frames"] - first_sample["spectrum_frames"]) / seconds
                print("SH1106 AirPlay", round(rate, 2), "FFT/s", round(fps, 2), "changed frames/s", pixels, "pixel changes")
                assert after["audio"]["source"] == "airplay" and after["oled"]
                assert rate >= 10 and fps >= 6 and pixels >= 20
                if bt_airplay:
                    assert sender.poll() is None
                    mark = pins.mark()
                    # Mark the exact point after which the receiver is expected
                    # to close the AirPlay transport. Do not ignore earlier errors.
                    os.pwrite(clock, b"T", 8)
                    bridge.http("/config.json", action="bluetooth", command="lab48")
                    bt = wait(lambda s: s["audio"]["source"] == "bluetooth" and s["bluetooth"]["playing"])
                    assert bt["bluetooth"]["airplay_takeovers"] == 1
                    assert bt["bluetooth"]["pcm_blocks"] > 0 and not bt["bluetooth"]["blocked"]
                    check_bt_playout(mark, 1200, "bt-over-airplay", 48000)
                    bridge.http("/config.json", action="bluetooth", command="lab-end")
                    print("PASS Bluetooth PCM preempted live AirPlay and retained I2S through RTSP teardown")
            else:
                pins.check_tone(mark, 830, "airplay", timeout=55, seconds=6)
        mark = pins.mark()
        wait(radio)
        pins.check_tone(mark, RADIO_TONE, "airplay-end")
        print("PASS AirPlay handoff and radio restoration")
    final = wait(radio)
    if "bluetooth" in final:
        print("Radio RAM at return", final["lms"]["ram"], "PSRAM", final["lms"]["psram"])
        time.sleep(4)
        final = wait(radio)
        print("Radio RAM settled", final["lms"]["ram"], "PSRAM", final["lms"]["psram"])
    check_luxe_led("radio", 0x001a00)
    Path("final.json").write_text(json.dumps(final, indent=2))


def check_airplay_totals(logs):
    """Include the end of playback. A short good sample can precede drift."""
    counts = re.findall(rb"AP2 playout totals late=(\d+) underruns=(\d+) overruns=(\d+) gaps=(\d+)", logs)
    assert counts, "Missing AirPlay teardown statistics"
    for row in counts:
        assert not any(map(int, row)), ("AirPlay late, underruns, overruns, gaps", row)
    print("PASS AirPlay session counters, zero late frames, underruns, overruns or gaps")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lab", type=Path, default=LAB, help="Contains esp-emu 1.4 and esp-emu-src/tools")
    parser.add_argument("--image", type=Path, required=True)
    parser.add_argument("--board", choices=["muse-luxe", "muse-proto", "mangacast-wrover"], required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--radio-only", action="store_true", help="Exclude LMS discovery and playback")
    parser.add_argument("--voice", nargs="+", type=Path, help="Local synthetic 16 kHz mono WAV fixtures")
    parser.add_argument("--voice-slot", type=int, choices=[0,1], default=1)
    parser.add_argument("--memory-probe-mib", choices=(4, 8), type=int,
                        help="Set the emulated PSRAM size and check a MnCast memory probe image")
    parser.add_argument("--radio-cycles", type=int, default=1, choices=range(1, 11),
                        help="Repeat the 44.1 kHz MP3 to 48 kHz AAC round trip on the same boot")
    parser.add_argument("--lms-cycles", type=int, default=1, choices=range(1, 6),
                        help="Repeat the handoff, including remote mute and unmute for multiple cycles")
    parser.add_argument("--provision", action="store_true", help="Use blank NVS and set up Wi-Fi by UART")
    parser.add_argument("--optical", action="store_true", help="Select MnCast optical, reboot, decode TX4")
    parser.add_argument("--icy", action="store_true", help="Require a live MP3 title distinct from the preset name")
    parser.add_argument("--sendspin", action="store_true", help="Test PIN exchange and 48 kHz streaming")
    parser.add_argument("--guest", action="store_true", help="Test temporary local multiroom invitations")
    parser.add_argument("--meter", action="store_true", help="Measure the OLED cadence on varying AirPlay PCM")
    parser.add_argument("--airplay-to-sendspin", action="store_true",
                        help="Start Sendspin during active AirPlay playback on MnCast")
    parser.add_argument("--bt-airplay", action="store_true", help="Inject Bluetooth PCM during AirPlay on a lab fixture")
    parser.add_argument("--ptp-no-lock", action="store_true", help="Keep sending RTP without the selected PTP master")
    parser.add_argument("--ptp-dropout", action="store_true", help="Drop PTP while AirPlay audio continues")
    parser.add_argument("--airplay-python", type=Path, help="Python interpreter with pyatv for an AirPlay test")
    parser.add_argument("--ota-audio", nargs=3, metavar=("TLS", "ASSETS", "COUNT"),
                        help="Check signed current release during simulated MnCast AAC playback")
    parser.add_argument("--ota-spacing", type=float, default=0, help="Seconds between OTA checks")
    args = parser.parse_args()
    ota = None
    if args.ota_audio:
        tls, assets, count = args.ota_audio
        if not 0 <= args.ota_spacing <= 30 or args.provision:
            parser.error("Use --ota-spacing from 0 to 30 seconds and pre-provisioned emulation")
        if args.board != "mangacast-wrover" or args.optical or not 2 <= int(count) <= 16:
            parser.error("Use --ota-audio with the MnCast DAC and 2 to 16 checks")
        ota = (Path(tls).resolve(strict=True), Path(assets).resolve(strict=True), int(count), args.ota_spacing)
    if args.memory_probe_mib and args.board != "mangacast-wrover":
        parser.error("--memory-probe-mib requires mangacast-wrover")
    if not __debug__ or socket.if_nameindex() != [(1, "lo")]:
        raise SystemExit("Require assertions and a new isolated namespace. Run via unshare -Urn.")
    merged = args.image.resolve(strict=True)
    if args.ptp_no_lock and (not args.airplay_python or args.board != "mangacast-wrover" or
                             args.meter or args.ptp_dropout or args.airplay_to_sendspin or args.bt_airplay):
        parser.error("--ptp-no-lock requires standalone MnCast AirPlay")
    if args.airplay_to_sendspin:
        if (not args.airplay_python or args.board != "mangacast-wrover" or
                args.meter or args.bt_airplay or args.ptp_dropout or args.optical):
            parser.error("--airplay-to-sendspin requires a standalone MnCast DAC and --airplay-python")
        args.sendspin = True
    if args.bt_airplay:
        args.meter = True
        if not json.loads(merged.with_name("bench.json").read_text())["https_fixture"]:
            parser.error("--bt-airplay requires the disposable Bluetooth fixture")
    if args.meter and (args.ptp_dropout or not args.airplay_python or args.board != "mangacast-wrover"):
        parser.error("--meter requires MnCast with --airplay-python and no --ptp-dropout")
    if args.ptp_dropout and (not args.airplay_python or args.board != "mangacast-wrover"):
        parser.error("--ptp-dropout requires MnCast with --airplay-python")
    if args.airplay_python:
        args.airplay_python = args.airplay_python.absolute()
    lab = args.lab.resolve(strict=True)
    sys.path.insert(0, str(lab / "esp-emu-src/tools"))
    from peripherals import Fixture
    pins = Fixture(args.board == "muse-luxe", args.board == "muse-proto")
    if args.voice:
        if not pins.mncast or args.optical or args.memory_probe_mib:
            parser.error("Use --voice on the standalone MnCast DAC build only")
        pins.set_voice(args.voice)
        pins.slot = args.voice_slot
    if args.optical:
        if not pins.mncast or args.provision:
            parser.error("--optical requires mangacast-wrover without --provision")
        from optical import OpticalFixture, select_optical, stereo_stations
        pins = OpticalFixture()
    args.output.mkdir(parents=True, exist_ok=True)
    os.chdir(args.output)
    if any(Path.cwd().iterdir()):
        raise SystemExit("Choose an empty output directory")
    image(merged, args.board, args.provision, ota is not None)
    for line in ("link set lo up", "tuntap add dev muse-lab mode tap",
                 "addr add 10.89.0.1/24 dev muse-lab", "link set muse-lab up"):
        subprocess.run(["ip", *line.split()], check=True)
    http = ThreadingHTTPServer((HOST, 9000), LabHTTP)
    http.icy = args.icy
    http.audio = {"/lab.mp3": tone(RADIO_TONE), "/lms.mp3": tone(LMS_TONE),
                  "/second.aac": tone(AAC_TONE, aac=True)}
    http.requests = []
    worker(http.serve_forever)
    cmd = [lab / "esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu",
           "--chip", "esp32", "--firmware", "test.bin", "--psram-size", f"{args.memory_probe_mib or (8 if args.voice else 4)}M",
           "--net", "tap,ifname=muse-lab,net=10.89.0.0/24", "--wifi-auth", "wpa2-psk",
           "--wifi-ssid", SSID, "--wifi-password", PASSWORD, "--cosim-tcp", "127.0.0.1:5604",
           "--uart-tcp", "127.0.0.1:5605", "--batch-size", "30000", "--timeout", "1200s" if ota else "360s"]
    if args.optical:
        select_optical(cmd, api, http.requests)
        stereo_stations(http)
    # A cold power cut does not send TCP FIN. Start our single-peer LMS
    # fixture only after the setup boot so its socket belongs to this run.
    slim = None if args.radio_only else Slim()
    with open("emulator.log", "xb") as log:
        proc = subprocess.Popen(cmd, stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)
        bridge = None
        try:
            worker(pins.attach)
            bridge = Bridge()
            if args.provision:
                # Allow time for the OTA-free lab boot, NVS and soft AP.
                deadline = time.monotonic() + 85
                while not pins.bus or pins.bus.now < 7_000_000_000:
                    if proc.poll() is not None or time.monotonic() >= deadline or pins.failure:
                        raise TimeoutError(("ESP-EMU not ready", pins.failure))
                    time.sleep(.15)
                state = json.loads(bridge.http("/status.json"))
                assert state["network"]["setup"] and not state["network"]["connected"]
                bridge.http("/config.json", action="save", preset=0, name="Lab",
                            url=f"http://{HOST}:9000/lab.mp3")
                bridge.http("/connect.json", ssid=SSID, **{"pass": PASSWORD})
                print("PASS blank NVS, setup AP and serial preset and Wi-Fi commands")
            check(proc, pins, bridge, http, slim, args.sendspin, args.airplay_python, args.guest,
                  args.lms_cycles, args.radio_cycles, args.memory_probe_mib, ota, args.ptp_dropout, args.meter, args.bt_airplay,
                  args.airplay_to_sendspin, args.ptp_no_lock)
        finally:
            if proc.poll() is None:
                proc.terminate()
            proc.wait(timeout=12)
            if bridge:
                bridge.close()
    logs = Path("uart.log").read_bytes()
    assert b"Guru Meditation" not in logs and b"stack overflow" not in logs and logs.count(b"rst:0x") <= 1
    if args.ptp_no_lock:
        # The RX queue is expected to fill. Require the device-side stall
        # marker, not a radio return due to the client finishing normally.
        assert re.search(rb"AP2 stalled rx=[1-9]\d{3,} decoded=\d+ played=0 ", logs), logs[-500:]
    elif args.airplay_python:
        check_airplay_totals(logs)
    print("PASS", args.board, "isolated ESP32 bench")


if __name__ == "__main__":
    main()
