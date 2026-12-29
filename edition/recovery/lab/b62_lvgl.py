"""Stock S3 player, private TAP and synthetic lab station. Run under unshare
like b59_pairing.py. Seed the lab filesystem with /btnGuide containing 1
(post-provisioning) or use the normal lab seed with --upgrade. Add --b63, --b64 or --b65 for later builds.
"""
import asyncio
import socket
from pathlib import Path
import sys
import threading
import time

from b61_tour import b, pair, wire, Display, Panel, attach

class Controls(Panel):
    def tick(self, now):
        if self.action == "hold":
            self.action=None
            self.bus.send(wire.analog_drive(now+2_000_000,1,728))
            self.bus.send(wire.analog_drive(now+1_600_000_000,1,3200))
        super().tick(now)

def check(state):
    d=state["display"]
    print("B62 renderer",d['lvgl_peak'], "stack",d['lvgl_stack'], "RAM", state["lms"]["ram"], "PSRAM",state["lms"]["psram"])
    print("Display telemetry", {k:v for k,v in d.items() if k.startswith("lvgl_")})
    assert 0<d["lvgl_peak"]<16384 and d["lvgl_stack"]>500
    assert d["lvgl_misses"]==0 and d["lvgl_busy_us"]>0
    assert not state["audio"]["short_writes"]

async def test(keys,lcd):
    state=await b.wait(lambda s:s["lms"]["uptime"]>=11,130)
    assert state["firmware"] == ("2.0-squeezelite-b65" if "--b65" in sys.argv else
                                 "2.0-squeezelite-b64" if "--b64" in sys.argv else
                                 "2.0-squeezelite-b63" if "--b63" in sys.argv else "2.0-squeezelite-b62")
    assert state["audio"]["source"]=="radio"
    lcd.frame().save("boot.png")
    check(state)
    async def press(key):
        start=keys.now
        keys.action=key
        limit=time.monotonic()+15
        while keys.now-start < 850_000_000:
            assert time.monotonic()<limit
            await asyncio.sleep(.05)
    if "--upgrade" in sys.argv:
        assert not state["display"]["menu"]
        second=await b.wait(lambda s:s["lms"]["uptime"]>=state["lms"]["uptime"]+5)
        frames=second["display"]["lvgl_frames"]-state["display"]["lvgl_frames"]
        dt=second["lms"]["uptime"]-state["lms"]["uptime"]
        print("Playback refresh", frames, "frames over", dt, "emulated seconds")
        assert frames>dt
        fresh=second["display"]["lvgl_fft"]-state["display"]["lvgl_fft"]
        spectrum=second["display"]["lvgl_spectrum"]-state["display"]["lvgl_spectrum"]
        print("FFT results",fresh,"changed spectrum areas",spectrum)
        assert 0<fresh<=frames+1
        assert 0<spectrum<=frames+1
        await press("hold")
        await b.wait(lambda s:s["display"]["menu"])
        await asyncio.sleep(.8)
        lcd.frame().save("settings.png")
        await press(1830)
        lcd.frame().save("submenu.png")
        check(await b.wait(lambda s:s["display"]["menu"]))
        # Entering Wi-Fi provisioning stops the player and its HTTP server.
        # Verify the LCD directly instead of waiting for a player API response.
        await press("dial")
        end=time.monotonic()+35
        while time.monotonic()<end:
            pic=lcd.frame()
            if all(min(pic.getpixel((x,y)))>220 for x,y in [(15,54),(127,163),(16,166)]) and max(pic.getpixel((23,61)))<40:
                await asyncio.sleep(1.5)
                lcd.frame().save("portal.png")
                break
            await asyncio.sleep(.3)
        else:
            lcd.frame().save("failure.png")
            raise AssertionError("Wi-Fi QR missing")
        print("PASS provisioned playback, CHECK, settings, connections, Wi-Fi QR")
        return
    assert state["display"]["menu"]
    async def step(i):
        pic=lcd.frame()
        pic.save(f"step{i}.png")
        # Six progress segments at y=56. The last two are blue and orange.
        actual=sum(max(pic.getpixel((20+j*50,57)))>180 for j in range(6))
        assert actual==i,(i,actual)
    await step(1)
    for i in range(2,7):
        await press(1830 if i==3 else "dial")
        await step(i)
    await press(383)
    await step(5)
    await press("dial")
    await step(6)
    await press("dial")
    after=await b.wait(lambda s:not s["display"]["menu"])
    lcd.frame().save("after.png")
    check(after)
    assert after["lms"]["uptime"]>state["lms"]["uptime"]
    assert after["update"] not in ("approved","review")
    for field in ("source","volume","preset","station"):
        assert state["audio"][field]==after["audio"][field],field
    print("PASS first-use tour, six LCD pages, dial, 2/3, playback, volume and OTA state")
    return after

if __name__=="__main__":
    b.mp3=Path(sys.argv[6]).read_bytes()
    pair.setup()
    keys,lcd=Controls(None),Display()
    guest=pair.launch(opts=["--cosim-tcp","127.0.0.1:5604","--control-tcp","127.0.0.1:5564"])
    try:
        threading.Thread(target=attach,args=(keys,lcd),daemon=True).start()
        after=asyncio.run(test(keys,lcd))
        if after:
            target=Path("cold.bin").resolve()
            with socket.create_connection(("127.0.0.1",5564),timeout=15) as c:
                c.sendall(f"read-region 0 0x800000 {target}\n".encode())
                c.recv(512)
            assert target.stat().st_size==0x800000
    finally:
        guest.terminate()
        guest.wait(timeout=12)
    if after:
        cold=pair.launch("cold.bin")
        try:
            state=asyncio.run(b.wait(lambda s:s["lms"]["uptime"]>=11,130))
            assert not state["display"]["menu"]
            for name in ("source","volume","preset","station"):
                assert state["audio"][name]==after["audio"][name]
            print("PASS cold restart goes to playback, guide stays closed")
        finally:
            cold.terminate()
            cold.wait(timeout=12)
