"""Two ESP32-S3 guests on private TAP devices, no external Sendspin server.

Usage in an empty dir under unshare -Urn, with the b41_sim.py prerequisites:
b56_pair.py LAB WEB BUILD SEED SECONDS PROGRAM_MP3 STANDBY_MP3 [--jarvis] [--rejoin] [--faults]
Use two different, non-copyrighted lab fixtures. Speech works for PROGRAM_MP3.
The two consoles and flash snapshots in this scratch directory are lab-only.
"""

from pathlib import Path
import json
import signal
import socket
import struct
import subprocess as sp
import sys
import threading
import time
import urllib.parse as url

import b41_sim as b

sys.path.insert(0, str(b.LAB / "esp-emu-src/tools"))
import cosim_tcp as io  # noqa: E402

other = "10.89.1.2"


def setup():
    assert __debug__ and [n for _, n in socket.if_nameindex()] == ["lo"]
    # No HA server in this namespace. A local action lets Jarvis actually
    # run before and after the group instead of waiting for a subscription.
    b.image(local_action=True)
    for a in (
        "link set lo up",
        "tuntap add dev muse-lab mode tap",
        "addr add 10.89.0.1/24 dev muse-lab",
        "link set muse-lab up",
    ):
        sp.run(["ip", *a.split()], check=True)
    s = b.ThreadingHTTPServer((b.host, 9000), b.Handler)
    threading.Thread(target=s.serve_forever, daemon=True).start()


def launch(f="emu.bin", iface="muse-lab", net="10.89.0.0", opts=()):
    cmd = [
        b.LAB / "esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu",
        "--chip",
        "esp32s3",
        "--firmware",
        f,
        "--psram-size",
        "8M",
        "--i2c-dev",
        "0:0x10",
        "--net",
        "tap,ifname="
        + iface
        + ",net="
        + net
        + ("/23" if iface == "muse-lab" else "/24"),
        "--wifi-auth",
        "wpa2-psk",
        "--wifi-fw-ap-password",
        "museradio",
        "--batch-size",
        "35000",
        "--timeout",
        "600s",
    ] + list(opts)
    return sp.Popen(
        cmd, stdout=open(f + ".log", "wb"), stderr=sp.STDOUT, stdin=sp.DEVNULL
    )


def sample(s):
    return {
        **{
            k: s["lms"][k]
            for k in ("uptime", "ram", "ram_block", "ram_min", "cpu0", "cpu1", "psram")
        },
        "audio": s["audio"],
        "fw": s["firmware"],
        "starts": b.starts,
        "ends": b.ends,
    }


def peer(ip, path="/api/system", data=None):
    old = b.radio
    try:
        b.radio = ip
        return b.api(path, None if data is None else url.urlencode(data))
    finally:
        b.radio = old


clocks = {}
done = threading.Event()


def pace(ps):
    # Bound skew between the virtual crystals; no access to the audio data.
    stopped = [False, False]
    try:
        while not done.is_set():
            now = time.monotonic()
            ts = [clocks.get(k, (0, 0)) for k in ["leader", "player"]]
            both = all(now - w < 0.08 and sim > 9e9 for w, sim in ts)
            for i, p in enumerate(ps):
                pause = both and ts[i][1] - ts[1 - i][1] > 3000000
                if pause != stopped[i] and p.poll() is None:
                    p.send_signal(signal.SIGSTOP if pause else signal.SIGCONT)
                    stopped[i] = pause
            time.sleep(0.0009)
    finally:
        for i, p in enumerate(ps):
            if stopped[i] and p.poll() is None:
                p.send_signal(signal.SIGCONT)


class Capture(io.Device):
    def __init__(self, name):
        super().__init__(None)
        self.name = name
        self.file = open(name + ".trace", "wb", buffering=262144)
        self.fmt = None

    def claims(self):
        return [io.i2s_claim(17)]

    def i2s_format(self, rx, rate, channels, bits):
        if not rx:
            self.fmt = (rate, channels, bits)

    def i2s_out(self, pcm):
        clocks[self.name] = (time.monotonic(), self.bus.now)
        if self.fmt:
            self.file.write(
                struct.pack(
                    "<QQIIII", self.bus.now, time.monotonic_ns(), *self.fmt, len(pcm)
                )
                + pcm
            )


def capture(port, name):
    dev = Capture(name)
    try:
        io.Session(port, [dev]).run()
    except (OSError, EOFError):
        pass
    finally:
        dev.file.close()


def rejected(data):
    try:
        peer(b.radio, "/api/group", data)
    except AssertionError as e:
        assert e.args[0] == ("/api/group", 409), e
    else:
        raise AssertionError("invalid or duplicate group start accepted")


def test():
    class Lab(b.Handler):
        def do_GET(self):
            if self.client_address[0] == other and self.path.startswith("/lab.mp3"):
                # The speaker cannot access the leader's station.
                try:
                    self.send_response(200)
                    self.send_header("Content-Type", "audio/mpeg")
                    self.end_headers()
                    while True:
                        for i in range(0, len(standby), 2048):
                            self.wfile.write(standby[i : i + 2048])
                            time.sleep(0.025)
                except OSError:
                    pass
                return
            return super().do_GET()

    b.Handler = Lab
    standby = Path(sys.argv[7]).read_bytes()
    b.mp3 = Path(sys.argv[6]).read_bytes()
    assert len(standby) > 4096 and len(b.mp3) > 4096 and standby != b.mp3
    setup()
    Path("b.bin").write_bytes(Path("emu.bin").read_bytes())
    for a in (
        "tuntap add dev muse-b mode tap",
        "addr add 10.89.1.1/24 dev muse-b",
        "link set muse-b up",
    ):
        sp.run(["ip", *a.split()], check=True)
    Path("/proc/sys/net/ipv4/ip_forward").write_text("1")
    Path("/proc/sys/net/ipv4/conf/muse-lab/proxy_arp").write_text("1")
    p = launch(opts=["--cosim-tcp", "127.0.0.1:5604"])
    guests = [p]
    try:
        v = launch("b.bin", "muse-b", "10.89.1.0", ["--cosim-tcp", "127.0.0.1:5605"])
        guests.append(v)
        time.sleep(1)
        for port, name in [(5604, "leader"), (5605, "player")]:
            threading.Thread(target=capture, args=(port, name), daemon=True).start()
        pacing = threading.Thread(target=pace, args=(guests,), daemon=True)
        pacing.start()
        t = time.monotonic()
        last = (0, 0)
        sessions = 2 if "--rejoin" in sys.argv else 1
        phase = "boot"
        check_rejection = "--faults" in sys.argv
        number = 1
        with open("load.jsonl", "w") as log:
            while time.monotonic() - t < 550:
                assert p.poll() is None and v.poll() is None
                try:
                    a = b.api()
                    c = peer(other)
                except (OSError, AssertionError):
                    if phase != "boot":
                        raise
                    time.sleep(0.5)
                    continue
                now, then = a["lms"]["uptime"], c["lms"]["uptime"]
                assert now >= last[0] and then >= last[1], "reboot"
                last = (now, then)
                if min(last) < 12:
                    time.sleep(1)
                    continue
                group = a["group"]
                sink = c["sendspin"]
                for radio in (a, c):
                    assert bool(radio["ha"]["armed"]) == b.jarvis
                assert not c["group"]["wake_paused"]
                assert bool(c["ha"]["detecting"]) == b.jarvis
                print(
                    json.dumps(
                        dict(
                            t=round(time.monotonic() - t, 3),
                            a=sample(a),
                            b=sample(c),
                            group=group,
                            sink=sink,
                            phase=phase,
                            session=number,
                        )
                    ),
                    file=log,
                    flush=True,
                )
                print(
                    now,
                    then,
                    phase,
                    group["state"],
                    group["frames"],
                    group["delay_ms"],
                    c["audio"]["source"],
                    sink["playing"],
                )
                if phase == "boot":
                    assert not group["active"] and c["audio"]["source"] == "radio"
                    assert not group["wake_paused"]
                    assert bool(a["ha"]["detecting"]) == b.jarvis
                    assert a["firmware"] == c["firmware"] and a["firmware"] in (
                        "2.0-squeezelite-b56", "2.0-squeezelite-b57", "2.0-squeezelite-b58",
                        "2.0-squeezelite-b59", "2.0-squeezelite-b60", "2.0-squeezelite-b61",
                        "2.0-squeezelite-b62", "2.0-squeezelite-b63", "2.0-squeezelite-b64",
                        "2.0-squeezelite-b65"
                    )
                    page = b.api("/system")
                    assert all(
                        marker in page
                        for marker in (b"groupStart", b"groupStop", b"/api/group")
                    )
                    Path("system.html").write_bytes(page)
                    rejected(dict(peer=b.radio))
                    rejected(dict(peer="192.0.2.1"))
                    rejected(dict(peer="not-an-address"))
                    data = dict(peer=other)
                    if number == 1 and not check_rejection:
                        data["token"] = peer(other, "/api/sendspin/token", {})["token"]
                    assert peer(b.radio, "/api/group", data)["ok"]
                    del data
                    start = now
                    rejected(dict(peer=other))
                    phase = "reject" if check_rejection else "pair"
                elif phase == "reject":
                    assert (
                        not group["frames"] and not sink["playing"] and now - start < 15
                    )
                    if not group["active"]:
                        assert group["state"] == "Check pairing token", group
                        assert not group["wake_paused"]
                        assert bool(a["ha"]["detecting"]) == b.jarvis
                        print("PASS no audio without initial token")
                        check_rejection = False
                        phase = "boot"
                        time.sleep(2)
                elif phase == "pair":
                    assert group["active"] and now - start < 30, group
                    if sink["playing"] and sink["time_synced"] and group["frames"] > 0:
                        assert sink["paired_connection"] and sink["codec"] == "PCM"
                        start = now
                        last_frames = 0
                        phase = "playing"
                elif phase == "playing":
                    assert group["wake_paused"]
                    if now - start >= 2:
                        assert not a["ha"]["detecting"]
                    assert (
                        group["error"] == -1
                        and not group["failures"]
                        and group["active"]
                    )
                    assert (
                        group["frames"] > last_frames
                        and sink["playing"]
                        and sink["time_synced"]
                    )
                    assert (
                        c["audio"]["source"] == "sendspin"
                        and sink["sample_rate"] == group["rate"]
                    )
                    assert not any(
                        sink[k]
                        for k in ("diagLosses", "diagForwardJumps", "diagWriteGaps")
                    )
                    for radio in [a, c]:
                        assert (
                            not radio["audio"]["short_writes"]
                            and not radio["audio"]["buffer_events"]
                        )
                    last_frames = group["frames"]
                    if now - start >= b.duration:
                        if "--faults" in sys.argv:
                            # Only the test process in this isolated namespace is stopped.
                            done.set()
                            pacing.join(timeout=3)
                            v.terminate()
                            v.wait(timeout=10)
                            for _ in range(90):
                                time.sleep(1)
                                leader = b.api()
                                assert leader["lms"]["uptime"] >= now
                                assert leader["audio"]["source"] == "radio"
                                if not leader["group"]["active"]:
                                    assert not leader["group"]["wake_paused"]
                                    assert bool(leader["ha"]["detecting"]) == b.jarvis
                                    print(
                                        "PASS lost player, solo radio",
                                        leader["group"],
                                        leader["lms"]["ram"],
                                    )
                                    return
                            raise TimeoutError("group did not release its lost peer")
                        assert peer(b.radio, "/api/group", dict(stop=1))["ok"]
                        start = now
                        phase = "return"
                elif phase == "return":
                    assert now - start < 15
                    if (
                        now - start > 6
                        and not group["active"]
                        and not sink["playing"]
                        and c["audio"]["source"] == "radio"
                    ):
                        assert not group["failures"] and group["state"] == "Off"
                        assert not group["wake_paused"]
                        assert bool(a["ha"]["detecting"]) == b.jarvis
                        assert (
                            a["audio"]["source"] == "radio"
                            and not a["audio"]["stopped"]
                        )
                        if number == sessions:
                            print("PASS paired PCM playback and return to radio")
                            return
                        number += 1
                        phase = "boot"
                time.sleep(1)
        raise TimeoutError(phase)
    finally:
        done.set()
        time.sleep(0.1)
        for guest in guests:
            if guest.poll() is None:
                guest.send_signal(signal.SIGCONT)
                guest.terminate()
            guest.wait(timeout=10)
        time.sleep(0.3)


if __name__ == "__main__":
    test()
