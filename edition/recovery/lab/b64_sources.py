"""Use the b62_lvgl.py arguments and an isolated unshare -Urn directory.

Add --pc for an enumerated, silent USB host, --power for a charger, and
--lms for an available LMS. Without flags the device is on battery.
For a cold boot test, run --pc --save-usb, then use its usb-seed.bin
as SEED in fresh directories with --restore-usb, with and without --pc.
"""
import argparse
import asyncio
from pathlib import Path
import socket
import sys
import threading
import time

from b61_tour import b, pair, wire, Panel, Session, Device
from cosim_tcp.devices.usb_host import UsbHost


class NoHost(Device):
    # Override esp-emu's automatic CDC host without enumerating the device.
    def claims(self):
        return [wire.usb_host_claim(0)]


class FrontPanel(Panel):
    def claims(self):
        return [wire.analog_claim(1), wire.gpio_claim((1 << 45) | (1 << 21))]

    def start(self, now):
        super().start(now)
        self.bus.drive(21, "--pc" in sys.argv or "--power" in sys.argv)


def attach(devices):
    for _ in range(130):
        try:
            session = Session(5604, devices, name="muse-sources-test")
            break
        except OSError:
            time.sleep(.1)
    else:
        raise TimeoutError("Cannot attach controls")
    session.run()


async def test(keys, pc, lms):
    state = await b.wait(lambda s: s["lms"]["uptime"] >= 12 and
                         s["lms"]["browser_available"] == lms, 90)
    assert state["firmware"] == "2.0-squeezelite-b64"
    assert state["display"]["usb_host"] == pc, state["display"]["usb_host"]
    assert not state["display"]["menu"]
    if "--restore-usb" in sys.argv:
        assert state["display"]["choices"][7] == 2
        assert state["audio"]["source"] == ("usb-audio" if pc else "radio")
        print("PASS saved USB boot, host", pc, "source", state["audio"]["source"])
        return
    assert state["audio"]["source"] == "radio" and not state["lms"]["page"]
    if "--save-usb" in sys.argv:
        assert pc
        choices = dict(enumerate(state["display"]["choices"]))
        choices[7] = 2
        pair.peer(b.radio, "/api/display", {f"s{k}": v for k, v in choices.items()})
        await b.wait(lambda s: s["display"]["choices"][7] == 2)
        await asyncio.sleep(2)
        target = Path("usb-seed.bin").resolve()
        size = b.SEED.stat().st_size
        with socket.create_connection(("127.0.0.1", 5564), timeout=15) as channel:
            channel.sendall(f"read-region {b.FS:#x} {size:#x} {target}\n".encode())
            channel.recv(512)
        assert target.stat().st_size == size
        print("PASS USB start-up saved in lab filesystem")
        return

    async def tap():
        start = keys.now
        keys.action = 728
        deadline = time.monotonic() + 15
        while keys.now - start < 1_000_000_000:
            assert time.monotonic() < deadline
            await asyncio.sleep(.05)
        current = await asyncio.to_thread(b.api)
        assert current["display"]["usb_host"] == pc
        return current

    if pc:
        current = await tap()
        assert current["audio"]["source"] == "usb-audio" and not current["lms"]["page"]
    if lms:
        current = await tap()
        assert current["lms"]["page"]
    current = await tap()
    assert current["audio"]["source"] == "radio" and not current["lms"]["page"]
    assert current["audio"]["preset"] == state["audio"]["preset"]
    print("PASS CHECK cycle", "host", pc, "LMS", lms, "preset preserved")


if __name__ == "__main__":
    pc, lms = "--pc" in sys.argv, "--lms" in sys.argv
    b.mp3 = Path(sys.argv[6]).read_bytes()
    pair.setup()
    if lms:
        for job in (b.discover, b.slim):
            threading.Thread(target=job, daemon=True).start()
    keys = FrontPanel(None)
    devices = [keys]
    if pc:
        parser = argparse.ArgumentParser()
        UsbHost.arguments(parser)
        devices.append(UsbHost(parser.parse_args([])))
    else:
        devices.append(NoHost(None))
    options = ["--cosim-tcp", "127.0.0.1:5604"]
    if "--save-usb" in sys.argv:
        options += ["--control-tcp", "127.0.0.1:5564"]
    guest = pair.launch(opts=options)
    try:
        threading.Thread(target=attach, args=(devices,), daemon=True).start()
        asyncio.run(test(keys, pc, lms))
    finally:
        guest.terminate()
        guest.wait(timeout=12)
