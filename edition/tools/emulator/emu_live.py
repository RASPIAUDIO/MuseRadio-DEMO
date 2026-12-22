"""Runs the real Muse Radio firmware in esp-emu with a display and a hand-driven front panel.

Started by emu_panel.py inside `unshare -Urn`, so the TAP network stays private.
Based on RaspiAudio's tools/bench-muse-browser.py (same lab, pins and ADC levels).

stdin, one event per line:
  pin GPIO 0|1          drive a knob pin (encoders 6/7 and 42/3, clicks 45 and 48)
  turn A B              one encoder detent: A falls first, then B
  adc MV                drive the button ladder on ADC1 channel 1 (3200 = released)
  settings              hold CHECK in guest time, retry once after display wake
  bat MV                battery gauge voltage on GPIO13
  usb 0|1               USB power detect on GPIO21
  quit
stdout: "S <json>" status lines from /api/system, other lines are log.
"""
import argparse, json, os, queue, runpy, socket, subprocess, sys, threading, time
from http.server import ThreadingHTTPServer
from pathlib import Path

p = argparse.ArgumentParser()
p.add_argument("--edition", type=Path, required=True)
p.add_argument("--lab", type=Path, required=True)
p.add_argument("--out", type=Path, required=True)
p.add_argument("--relay", type=Path, help="folder with unix sockets 3483 and 9000 to a real LMS")
p.add_argument("--smoke",action="store_true")
a = p.parse_args()

browser = runpy.run_path(str(a.edition / "tools/bench-muse-browser.py"))
bench = browser["bench"]
HOST = bench["HOST"]
a.out.mkdir(parents=True, exist_ok=True)
bench["fixture"](a.out, a.lab)
for command in ("link set lo up", "tuntap add dev muse-lab mode tap",
                "addr add 10.89.0.1/24 dev muse-lab", "link set muse-lab up"):
    subprocess.run(["ip", *command.split()], check=True)


def pipe(x, y):
    try:
        while data := x.recv(65536):
            y.sendall(data)
    except OSError:
        pass
    finally:
        for s in (x, y):
            try:
                s.shutdown(socket.SHUT_RDWR)
            except OSError:
                pass


def forward(port):
    """TCP on the private network to a unix socket that the parent relays to the real LMS."""
    srv = bench["listen"](port)
    while True:
        try:
            conn = srv.accept()[0]
        except TimeoutError:
            continue
        # Relayed connections stay open while idle (SlimProto can be quiet for long).
        conn.settimeout(None)
        up = socket.socket(socket.AF_UNIX)
        up.settimeout(None)
        try:
            up.connect(str(a.relay / str(port)))
        except OSError as e:
            print("relay", port, e, flush=True)
            conn.close()
            continue
        threading.Thread(target=pipe, args=(conn, up), daemon=True).start()
        threading.Thread(target=pipe, args=(up, conn), daemon=True).start()


def hold_slim():
    """RaspiAudio's test peer: accept SlimProto and keep the connection open."""
    srv = bench["listen"](3483)
    def drain(c):
        c.settimeout(None)
        while c.recv(4096):
            pass
    while True:
        try:
            conn = srv.accept()[0]
        except TimeoutError:
            continue
        threading.Thread(target=drain, args=(conn,), daemon=True).start()


if a.relay:
    reply = b"EJSON\x049000"
    for port in (3483, 9000):
        threading.Thread(target=forward, args=(port,), daemon=True).start()
else:
    reply = b"EJSON\x049001CLIP\x049090"
    http = ThreadingHTTPServer((HOST, 9001), browser["Rpc"])
    threading.Thread(target=http.serve_forever, daemon=True).start()
    threading.Thread(target=hold_slim, daemon=True).start()

radio = {}


def discovery():
    udp = bench["listen"](3483, socket.SOCK_DGRAM)
    while True:
        try:
            _, addr = udp.recvfrom(1024)
        except TimeoutError:
            continue
        radio["ip"] = addr[0]
        udp.sendto(reply, addr)


threading.Thread(target=discovery, daemon=True).start()

log = (a.out / "boot.log").open("wb")
emulator = a.lab / "esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu"
proc = subprocess.Popen([str(emulator), "--chip", "esp32s3", "--firmware", str(a.out / "flash.bin"),
                         "--psram-size", "8M", "--i2c-dev", "0:0x10", "--net",
                         "tap,ifname=muse-lab,net=10.89.0.0/24", "--wifi-auth", "wpa2-psk",
                         "--wifi-fw-ap-password", "museradio", "--cosim-tcp", "127.0.0.1:5604",
                         "--batch-size", "50000", "--timeout", "86400s"],
                        stdin=subprocess.DEVNULL, stdout=log, stderr=subprocess.STDOUT)

events = queue.Queue()


def read_input():
    for line in sys.stdin:
        if line.startswith("get ") and "ip" in radio:
            # Fetch a page from the radio (the portal, for example) in the background.
            def fetch(path=line.split()[1]):
                import urllib.request
                try:
                    body = urllib.request.urlopen(f"http://{radio['ip']}{path}", timeout=60).read()
                    print("GET", path, len(body), "bytes", flush=True)
                except Exception as e:
                    print("GET", path, "failed:", e, flush=True)
            threading.Thread(target=fetch, daemon=True).start()
            continue
        events.put(line.split())
    events.put(["quit"])


if not a.smoke: threading.Thread(target=read_input, daemon=True).start()


def status():
    profiles = a.smoke and os.environ.get("MUSE_SOUND_PROFILES") == "1"
    last_dsp = None
    last = None
    while proc.poll() is None:
        time.sleep(1)
        if "ip" not in radio:
            continue
        try:
            s = bench["call"](radio["ip"], "/api/system")
            text = json.dumps({"display":s.get("display"),"source": s["audio"]["source"], "volume": s["audio"].get("volume"),
                               "lms": {k: s["lms"].get(k) for k in ("connected", "page", "browsing", "browser_available")}})
        except Exception:
            continue
        if profiles and s.get("dsp") != last_dsp:
            last_dsp = s["dsp"]
            with (a.out / "profiles.jsonl").open("a") as f:
                print(json.dumps({"dsp": last_dsp, "volume": s["audio"]["volume"]}), file=f)
        if text != last:
            print("S", text, flush=True)
            last = text


threading.Thread(target=status, daemon=True).start()

sys.path.insert(0, str(a.lab / "esp-emu-src/tools"))
from cosim_tcp.device import Device, Session
from cosim_tcp import wire
from cosim_tcp.devices.lcd_view import LcdView, Panel as LcdPanel


class RawPanel(LcdPanel):
    """Keeps the pixels as written. Inversion (INVON/INVOFF) is a display mode
    of the panel, applied to the whole screen when it is shown."""

    def pixels(self, tx):
        inverted, self.inverted = self.inverted, False
        try:
            super().pixels(tx)
        finally:
            self.inverted = inverted

MS = 1000000
PINS = (6, 7, 45, 42, 3, 48)
USB_DETECT, BATTERY = 21, 13


class Panel(Device):
    cursor = 0
    hold_start = None
    last_progress = None
    retried = False

    def settings_hold(self, now):
        # A sleeping Muse consumes the entire first press. Read the actual menu
        # event from the guest before deciding whether another hold is needed.
        elapsed = (now - self.hold_start) // MS
        if elapsed < 0:
            return
        if self.last_progress is None:
            self.bus.send(wire.analog_drive(now + 2 * MS, 1, 728))
        hold_ms = 1550 if os.getenv("MUSE_PANEL_B39") else 5350
        if elapsed < hold_ms:
            remaining = max(1, (hold_ms - elapsed + 999) // 1000)
            if self.last_progress != remaining:
                print("HOLD", remaining, flush=True)
                self.last_progress = remaining
        elif self.last_progress:
            self.bus.send(wire.analog_drive(now + 2 * MS, 1, 3200))
            self.last_progress = 0
        elif elapsed >= hold_ms + 550:
            with (a.out / "boot.log").open("rb") as stream:
                stream.seek(self.log_start)
                opened = b"Settings menu opened" in stream.read()
            if not opened and not self.retried:
                self.retried = True
                self.hold_start = now
                self.last_progress = None
                return
            self.hold_start = None
            print("HOLD", "done" if opened else "failed", flush=True)

    def claims(self):
        return [wire.analog_claim(1), wire.analog_claim(BATTERY),
                wire.gpio_claim(sum(1 << p for p in PINS) | (1 << USB_DETECT))]

    def start(self, now):
        self.bus.send(wire.analog_drive(now, 1, 3200))
        for pin in PINS:
            self.bus.drive(pin, True)
        self.bus.drive(USB_DETECT, False)
        self.bus.send(wire.analog_drive(now, BATTERY, 1900))

    def tick(self, now):
        if self.hold_start is not None:
            self.settings_hold(now)
        if a.smoke:
            # Use guest time. Host timing varies by an order of magnitude across lab machines.
            if not self.cursor:
                self.cursor=1
                sequence=[(10000,"usb 1"),(12000,"playback"),(12500,"adc 728"),
                                    (18000,"adc 3200"),(19100,"settings"),(19500,"adc 1830"),
                                    (19700,"adc 3200"),(20600,"connections"),(21000,"adc 728"),
                                    (21200,"adc 3200"),(22300,"returned")]
                if os.environ.get("MUSE_SMOKE_36")=="1":
                    # Overwrite slot 2 in the disposable Lab FM filesystem only.
                    sequence.extend([(22600,"adc 1830"),(25000,"adc 3200"),(26200,"favorite"),
                                     (27000,"adc 728"),(32600,"adc 3200")])
                    sequence.extend((33600+230*i,"turn 7 6") for i in range(8))
                    sequence.extend([(36100,"adc 1830"),(36300,"adc 3200"),(37500,"alarm"),
                                     (37900,"adc 383"),(38100,"adc 3200")])
                    sequence.extend((38900+225*i,"turn 6 7") for i in range(7))
                    sequence.extend([(41100,"adc 1830"),(41300,"adc 3200")])
                    sequence.extend((42200+220*i,"turn 7 6") for i in range(6))
                    sequence.extend([(44400,"adc 1830"),(44650,"adc 3200"),(45300,"turn 7 6"),
                                     (46100,"adc 1830"),(46300,"adc 3200"),(48200,"meters"),
                                     (48600,"adc 728"),(48800,"adc 3200"),(50600,"vu"),(51000,"quit")])
                else:
                    sequence.append((22600,"quit"))
                if os.environ.get("MUSE_PANEL_B39")=="1":
                    # Test the shorter CHECK gesture and the new menu on real ADC input.
                    sequence[3]=(14050,"adc 3200")
                    sequence.insert(3,(13300,"check-hint"))
                    sequence.pop()
                    sequence.extend([(51200,"adc 728"),(52750,"adc 3200")])
                    sequence.extend((53700+230*i,"turn 7 6") for i in range(9))
                    sequence.extend([(56300,"adc 1830"),(56500,"adc 3200"),(57800,"actions"),
                                     (58200,"adc 728"),(58400,"adc 3200"),(59800,"quit")])
                if os.environ.get("MUSE_B39_BUTTONS")=="1":
                    from button_smoke import steps
                    sequence=steps()
                if os.environ.get("MUSE_FIRST_BOOT")=="1":
                    from wifi_smoke import steps
                    sequence=steps()
                if os.environ.get("MUSE_CAPTURE_STARTUP")=="1":
                    sequence=[(1000,"boot-1"),(1750,"boot-2"),(2250,"boot-3"),(3000,"quit")]
                if os.environ.get("MUSE_SOUND_PROFILES") == "1":
                    from profile_smoke import steps
                    sequence = steps()
                self.sequence=iter(sequence)
                self.next=next(self.sequence)
            if now>=self.next[0]*MS:
                action=self.next[1]
                if action=="quit": raise KeyboardInterrupt
                if " " in action: events.put(action.split())
                else:
                    devices[1].write_picture()
                    (a.out/(action+".png")).write_bytes((a.out/"screen.png").read_bytes())
                self.next=next(self.sequence)
        while True:
            try:
                ev = events.get_nowait()
            except queue.Empty:
                return
            at = max(now + 2 * MS, self.cursor)
            if ev[0] == "quit":
                raise KeyboardInterrupt
            if self.hold_start is not None:
                if ev[0] == "settings" or ev[0] == "adc":
                    continue
            if ev[0] == "settings":
                self.hold_start = max(at, 11000 * MS)
                self.last_progress = None
                self.retried = False
                self.log_start = (a.out / "boot.log").stat().st_size
                continue
            if ev[0] == "pin":
                self.bus.drive(int(ev[1]), ev[2] == "1", at)
                self.cursor = at + 90 * MS
            elif ev[0] == "turn":
                first, second = int(ev[1]), int(ev[2])
                for i, pin in enumerate((first, second, first, second)):
                    self.bus.drive(pin, i >= 2, at + 3 * MS * (i + 1))
                self.cursor = at + 15 * MS
            elif ev[0] == "bat":
                self.bus.send(wire.analog_drive(at, BATTERY, int(ev[1])))
            elif ev[0] == "usb":
                self.bus.drive(USB_DETECT, ev[1] == "1", at)
            elif ev[0] == "adc":
                self.bus.send(wire.analog_drive(at, 1, int(ev[1])))
                # Even a quick mouse click must survive the 25 ms guest debounce.
                self.cursor = at + 90 * MS


class MuseLcd(LcdView):
    """TFT_eSPI toggles CS (GPIO40) itself, so the claim names the bus pads too:
    SCLK 12 and MOSI 8. The emulator then finds the bus from them."""

    def claims(self):
        return [wire.ld(3, wire.field(1, wire.varint(40)) + wire.field(2, wire.varint(12)) +
                        wire.field(3, wire.varint(8)))]

    def __init__(self, args):
        super().__init__(args)
        self.panel = RawPanel(args.dc)

    def render(self):
        """The visible 320x240 landscape area as the Muse's IPS panel shows it:
        that panel inverts natively, so INVON gives the colours as written."""
        p = self.panel
        rows = []
        for y in range(240):
            row = bytes(p.fb[y * 512 * 3:(y * 512 + 320) * 3])
            rows.append(row if p.inverted else bytes(255 - v for v in row))
        return 320, 240, iter(rows)

    def write_picture(self):   # atomic, so the window never reads half a file
        from cosim_tcp.picture import png
        tmp = self.args.out + ".tmp"
        with open(tmp, "wb") as f:
            f.write(png(*self.render()))
        os.replace(tmp, self.args.out)
        self.written += 1
        self.dirty = False
        self.last_write = time.monotonic()


screen = argparse.Namespace(cs=40, dc=39, out=str(a.out / "screen.png"), every=0.08)
devices = [Panel(None), MuseLcd(screen)]
session = None
for _ in range(100):
    try:
        session = Session(5604, devices, name="muse-panel")
        break
    except OSError:
        time.sleep(0.1)
try:
    if session is None:
        raise SystemExit("could not attach to the emulator")
    session.run()
except KeyboardInterrupt:
    pass
finally:
    if proc.poll() is None:
        proc.send_signal(2)
        try:
            proc.wait(10)
        except subprocess.TimeoutExpired:
            proc.kill()

if a.smoke and os.environ.get("MUSE_FIRST_BOOT") == "1":
    from wifi_smoke import verify
    verify(a.out)
