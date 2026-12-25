"""Stock S3 player, private TAP and synthetic lab station. Run under unshare
like b59_pairing.py. Seed the lab filesystem with /btnGuide containing 1
(post-provisioning) or use the normal lab seed with --upgrade.
"""
import asyncio
import socket
from pathlib import Path
import sys
import threading
import time

from b59_pairing import b, pair, wire, Display, Session, Device

class Panel(Device):
    def claims(self):
        return [wire.analog_claim(1),wire.gpio_claim(1 << 45)]

    def start(self, now):
        self.bus.send(wire.analog_drive(now,1,3200))
        self.bus.drive(45,True)
        self.action=None
        self.now=now

    def tick(self, now):
        self.now=now
        if not self.action:
            return
        key,self.action=self.action,None
        if key=="dial":
            self.bus.drive(45,False,now+2_000_000)
            self.bus.drive(45,True,now+182_000_000)
        else:
            self.bus.send(wire.analog_drive(now+2_000_000,1,key))
            self.bus.send(wire.analog_drive(now+182_000_000,1,3200))

def attach(panel,lcd):
    for _ in range(130):
        try:
            session=Session(5604,[panel,lcd],name="muse-guide-test")
            break
        except OSError:
            time.sleep(.1)
    else:
        raise TimeoutError("LCD not attached")
    session.run()

async def test(keys,lcd):
    state=await b.wait(lambda s:s["lms"]["uptime"]>=11,130)
    assert state["firmware"]=="2.0-squeezelite-b61"
    assert state["audio"]["source"]=="radio"
    lcd.frame().save("boot.png")
    if "--upgrade" in sys.argv:
        assert not state["display"]["menu"]
        print("PASS existing Wi-Fi setup boots to playback")
        return
    assert state["display"]["menu"]
    async def press(key):
        start=keys.now
        keys.action=key
        limit=time.monotonic()+15
        while keys.now-start < 850_000_000:
            assert time.monotonic()<limit
            await asyncio.sleep(.05)
    async def step(i):
        pic=lcd.frame()
        pic.save(f"step{i}.png")
        # Six progress segments at y=53. The last two are blue and orange.
        actual=sum(max(pic.getpixel((20+j*50,54)))>180 for j in range(6))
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
    assert after["lms"]["uptime"]>state["lms"]["uptime"]
    assert after["update"] not in ("approved","review")
    for field in ("source","volume","preset","station"):
        assert state["audio"][field]==after["audio"][field],field
    print("PASS first-use tour, six LCD pages, dial, 2/3, playback, volume and OTA state")
    return after

if __name__=="__main__":
    b.mp3=Path(sys.argv[6]).read_bytes()
    pair.setup()
    keys,lcd=Panel(None),Display()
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
