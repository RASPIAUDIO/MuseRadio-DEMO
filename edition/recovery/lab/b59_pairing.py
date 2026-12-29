"""Read the PIN from emulated LCD pixels on a stock player. No firmware test hooks.

Run in an empty directory inside unshare -Urn, with the b41_sim.py prerequisites
plus Pillow. Arguments: LAB WEB BUILD SEED 20 LAB_MP3 [--cancel] [--clock | --menu] [--b58 | --b60 | --b62 | --b63 | --b64 | --b65].
Use a local synthetic speech fixture. Only the disposable lab radio sees the
server. The PIN is never printed. Any screenshots stay in the lab directory.
"""
import argparse
import asyncio
from pathlib import Path
import re
import sys
import threading
import time

from PIL import Image
from aiosendspin.models.types import PairingCodeFormat, PairMethod
from aiosendspin.noise.pairing import PairingAttempt

import b56_pair as pair
from b56_pair import b
from cosim_tcp import wire
from cosim_tcp.device import Device, Session
from cosim_tcp.devices.lcd_view import LcdView, Panel


hold = threading.Event()
menu = "--menu" in sys.argv
lvgl = any(flag in sys.argv for flag in ("--b62", "--b63", "--b64", "--b65"))


class Buttons(Device):
    def claims(self):
        return [wire.analog_claim(1)]

    def start(self, now):
        self.bus.send(wire.analog_drive(now, 1, 3200))

    def tick(self, now):
        if hold.is_set():
            hold.clear()
            self.bus.send(wire.analog_drive(now + 2_000_000, 1, 728))
            self.bus.send(wire.analog_drive(now + 1_600_000_000, 1, 3200))


class RawPanel(Panel):
    def pixels(self, tx):
        # Like tools/emulator/emu_live.py, emulate the natively inverted panel.
        original, self.inverted = self.inverted, False
        try:
            super().pixels(tx)
        finally:
            self.inverted = original


class Display(LcdView):
    def __init__(self):
        super().__init__(argparse.Namespace(cs=40, dc=39, every=0.25, out="lcd.png"))
        self.panel = RawPanel(39)

    def write_picture(self):
        self.dirty = False
        self.last_write = time.monotonic()

    def frame(self):
        return Image.frombytes("RGB", (512, 512), bytes(self.panel.fb)).crop((0, 0, 320, 240))


def digit_shapes():
    if lvgl:
        # Compare the LCD to the exact two-bit glyphs of the LVGL PIN card.
        name = "muse15.c" if menu else "muse54.c"
        font = (Path(__file__).resolve().parents[1] / "graphics/fonts" / name).read_text()
        dims = re.findall(r"\.adv_w = (\d+), \.box_w = (\d+), \.box_h = (\d+)", font)
        shapes = {}
        for i in range(10):
            advance,w,h = map(int,dims[i+(17 if menu else 6)])
            body = font.split(f"/* U+003{i} ",1)[1].split("*/",1)[1].split("/*",1)[0]
            pixels = bytes(255 if (int(b,16)>>shift)&3 == 3 else 0
                           for b in re.findall(r"0x[0-9a-fA-F]+",body) for shift in (6,4,2,0))
            glyph = Image.frombytes("L",(w,h),pixels[:w*h])
            if menu:
                shapes[str(i)] = (glyph.tobytes(), w, (advance+8)//16)
            else:
                shapes[glyph.crop(glyph.getbbox()).tobytes()] = str(i)
        assert len(shapes)==10
        return shapes
    # Build templates from TFT_eSPI's own font 4. Every digit occupies 14x26.
    src = Path(__file__).resolve().parents[2] / "targets/muse-radio/libraries/TFT_eSPI/Fonts"
    font = (src / "Font32rle.c").read_text()
    shapes = {}
    for i in range(10):
        if menu:
            small = (src / "Font16.c").read_text()
            body = small.split(f"chr_f16_3{i}[16]", 1)[1].split("};", 1)[0]
            bits = bytes(int(x, 16) for x in re.findall(r"0x[0-9a-fA-F]+", body))
            glyph = Image.frombytes("1", (8, 16), bits).convert("L")
            shapes[glyph.tobytes()] = str(i)
            continue
        body = font.split(f"chr_f32_3{i}[]", 1)[1].split("};", 1)[0]
        pixels = []
        for run in re.findall(r"0x[0-9a-fA-F]+", body):
            n = int(run, 16)
            pixels.extend([255 if n & 128 else 0] * (1 + (n & 127)))
        assert len(pixels) == 14 * 26
        glyph = Image.frombytes("L", (14, 26), bytes(pixels)).resize((28, 52), Image.Resampling.NEAREST)
        shapes[glyph.crop(glyph.getbbox()).tobytes()] = str(i)
    assert len(shapes) == 10
    return shapes


def read_pin(image, shapes):
    # All six cells must match in full. A partially painted code is ignored.
    red = image.getchannel("R").point(lambda x: 255 if x > 235 else 0)
    if lvgl and menu:
        # Header keeps the menu visible. Read proportional digits after "PIN ".
        x = 70
        digits = ""
        for _ in range(6):
            for char,(bits,w,advance) in shapes.items():
                if red.crop((x,8,x+w,18)).tobytes() == bits:
                    digits += char
                    x += advance
                    break
            else:
                return ""
        return digits
    if lvgl and not menu:
        band = red.crop((0,103,320,165))
        cols = list(band.getprojection()[0]) + [0]
        start = None
        digits = ""
        for x,lit in enumerate(cols):
            if lit and start is None:
                start = x
            if not lit and start is not None:
                cell = band.crop((start,0,x,band.height))
                digits += shapes.get(cell.crop(cell.getbbox()).tobytes(),"?")
                start = None
        return digits if len(digits)==6 and digits.isdigit() else ""
    if menu:
        for start in range(170, 200):
            digits = "".join(shapes.get(red.crop((x, 4, x+8, 20)).tobytes(), "")
                             for x in range(start, start+48, 8))
            if len(digits) == 6:
                return digits
        return ""
    digits = ""
    for x in range(76, 244, 28):
        tile = red.crop((x, 103, x + 28, 161))
        digits += shapes.get(tile.crop(tile.getbbox()).tobytes(), "")
    return digits if len(digits) == 6 else ""


def listen(lcd):
    for _ in range(130):
        try:
            session = Session(5604, [Buttons(None), lcd], name="muse-pairing-test")
            break
        except OSError:
            time.sleep(0.1)
    else:
        raise TimeoutError("LCD not attached")
    session.run()


async def run(lcd):
    state = await b.wait(lambda s: s["lms"]["uptime"] >= 12 and s["audio"]["source"] == "radio", 120)
    assert state["firmware"] == ("2.0-squeezelite-b65" if "--b65" in sys.argv else
                                  "2.0-squeezelite-b64" if "--b64" in sys.argv else
                                  "2.0-squeezelite-b63" if "--b63" in sys.argv else
                                  "2.0-squeezelite-b62" if "--b62" in sys.argv else
                                  "2.0-squeezelite-b58" if "--b58" in sys.argv else
                                  "2.0-squeezelite-b60" if "--b60" in sys.argv else "2.0-squeezelite-b59")
    print("Booted", state["firmware"], "LCD transfers", lcd.transfers)
    assert not state["display"]["menu"] and not state["sendspin"]["pairings"]
    if menu:
        hold.set()
        await b.wait(lambda s: s["display"]["menu"])
        print("PASS Settings open via CHECK")
    if "--clock" in sys.argv:
        choices = state["display"]["choices"][:]
        choices[0] = choices[1] = choices[4] = 1  # 15 s, show clock
        choices[19] = 0  # time since last input
        body = "&".join(f"s{i}={v}" for i, v in enumerate(choices))
        await asyncio.to_thread(b.api, "/api/display", body)
        await b.wait(lambda s: s["display"]["clock_drawn"], 120)
        print("PASS idle clock shown before requesting pairing")
    lcd.frame().save("before.png")
    assert lcd.transfers > 1000
    shapes = digit_shapes()
    server = b.SendspinServer(asyncio.get_running_loop(), b.Identity.generate(), "Music Assistant Lab",
                              pairing_store=b.InMemoryServerPairingStore(), allow_noncompliant_clients=False)
    address = f"ws://{b.radio}:8928/sendspin"
    entered = asyncio.Event()
    visible = asyncio.Event()
    code = ""

    async def supply():
        nonlocal code
        entered.set()
        for _ in range(150):
            await asyncio.sleep(.2)
            frame = lcd.frame()
            code = read_pin(frame, shapes)
            if code:
                visible.set()
                print("LCD read six digits")
                await asyncio.sleep(.7)
                check = await asyncio.to_thread(b.api)
                assert check["display"]["screen"] == "on"
                assert check["display"]["menu"] == menu and check["audio"]["source"] == "radio"
                assert code not in str(check) and code.encode() not in Path("emu.bin.log").read_bytes()
                assert read_pin(lcd.frame(), shapes) == code
                lcd.frame().save("lab-prompt.png")
                if "--cancel" in sys.argv:
                    await asyncio.Event().wait()
                return code
        lcd.frame().save("missing.png")
        raise AssertionError("Six digits missing on LCD")

    try:
        await server.start_server(host=b.host, discover_clients=False)
        await asyncio.wait_for(server.connect_to_client_and_wait(address, for_playback=False), 35)
        await b.wait(lambda s: s["sendspin"]["connected"] and not s["sendspin"]["paired_connection"])
        client, = server.clients
        cid = client.client_id
        server.register_client_url(cid, address)
        print("Guest connection ready")
        attempt = PairingAttempt(PairMethod.DYNAMIC_PAIRING_CODE,
                                 pairing_code_provider=supply, pairing_format=PairingCodeFormat.DIGITS)
        job = asyncio.create_task(server.initiate_pairing(cid, attempt))
        try:
            await asyncio.wait_for(entered.wait(), 30)
            if "--b58" in sys.argv:
                await asyncio.sleep(6)
                assert not visible.is_set() and not job.done()
                print("PASS B58 reproduces the invisible prompt")
                return
            if "--cancel" in sys.argv:
                await asyncio.wait_for(visible.wait(), 25)
                await asyncio.sleep(1.5)
                await server.end_pairing(cid)
                await asyncio.wait_for(asyncio.gather(job, return_exceptions=True), 20)
            else:
                await asyncio.wait_for(job, 55)
        finally:
            if not job.done():
                job.cancel()
                await asyncio.gather(job, return_exceptions=True)
        paired = "--cancel" not in sys.argv
        status = await b.wait(lambda s: s["sendspin"]["paired_connection"] == paired
                             and s["sendspin"]["pairings"] == int(paired))
        assert status["lms"]["uptime"] >= state["lms"]["uptime"]
        assert status["display"]["menu"] == menu
        assert status["audio"]["source"] == "radio" and not status["group"]["active"]
        for _ in range(50):
            await asyncio.sleep(.25)
            if not read_pin(lcd.frame(), shapes):
                break
        await asyncio.sleep(1)
        frame = lcd.frame()
        frame.save("after.png")
        assert code and not read_pin(frame, shapes)
        assert code.encode() not in Path("emu.bin.log").read_bytes()
        print("PASS", "paired" if paired else "cancelled", "card cleared, local radio retained")
    finally:
        await server.close()


if __name__ == "__main__":
    b.mp3 = Path(sys.argv[6]).read_bytes()
    pair.setup()
    lcd = Display()
    guest = pair.launch(opts=["--cosim-tcp", "127.0.0.1:5604"])
    try:
        threading.Thread(target=listen, args=(lcd,), daemon=True).start()
        asyncio.run(run(lcd))
    finally:
        guest.terminate()
        guest.wait(timeout=12)
