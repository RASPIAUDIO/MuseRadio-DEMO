"""Two WROVER guests, private TAPs, real MR60 and Sendspin. Run under unshare -Urn."""
import argparse
import contextlib
import json
import os
from pathlib import Path
import select
import signal
import socket
import subprocess
import sys
import threading
import time

import smoke

LEADER = "10.89.0.2"
PLAYER = "10.89.1.2"
AUDIO = 8928
INVITE = 48930


def transport():
    # ESP-EMU uses the same fixed address on every TAP with the same subnet.
    # Join two private test subnets at the application transport layer only.
    # No guest packet contents, handshakes, proofs or stream data are synthesized.
    with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as incoming, \
            socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as outgoing:
        incoming.bind(("", INVITE))
        outgoing.bind(("10.89.1.1", 48928))
        outgoing.settimeout(1.0)
        while True:
            data, origin = incoming.recvfrom(1024)
            if origin[0] != LEADER or not data.startswith((b"MR60?", b"MR60!")):
                continue
            outgoing.sendto(data, (PLAYER, INVITE))
            try:
                reply, peer = outgoing.recvfrom(1024)
            except TimeoutError:
                continue
            if peer == (PLAYER, INVITE) and reply.startswith((b"MR60+", b"MR60=")):
                incoming.sendto(reply, origin)


def stream():
    with socket.socket() as listener:
        listener.bind((smoke.HOST, AUDIO))
        listener.listen(2)
        while True:
            src, origin = listener.accept()
            with src:
                if origin[0] != LEADER:
                    continue
                try:
                    with socket.create_connection((PLAYER, AUDIO), timeout=5) as dst:
                        while True:
                            readable = select.select([src, dst], [], [], 30)[0]
                            if not readable:
                                break
                            a = readable[0]
                            b = src if a is dst else dst
                            data = a.recv(65536)
                            if not data:
                                break
                            b.sendall(data)
                except OSError:
                    pass


def pace(done, guests, cards):
    """Keep the two virtual clocks close. Never synthesize PCM or modify timestamps."""
    stopped = [False, False]
    try:
        while not done.is_set():
            ticks = [card.bus.now if card.bus else 0 for card in cards]
            for i, guest in enumerate(guests):
                pause = min(ticks) > 1_000_000_000 and ticks[i] - ticks[1-i] > 4_000_000
                if pause != stopped[i] and guest.poll() is None:
                    guest.send_signal(signal.SIGSTOP if pause else signal.SIGCONT)
                    stopped[i] = pause
            done.wait(.001)
    finally:
        for i, guest in enumerate(guests):
            if stopped[i] and guest.poll() is None:
                guest.send_signal(signal.SIGCONT)


def api(addr=LEADER, **form):
    # All API calls are from this one thread.
    with contextlib.ExitStack() as cleanup:
        cleanup.callback(setattr, smoke, "RADIO", smoke.RADIO)
        smoke.RADIO = addr
        return smoke.api("/config.json", **form) if form else smoke.api()


def test(clients, cards, aac):
    def wait(predicate, deadline=65):
        end = time.monotonic() + deadline
        while time.monotonic() < end:
            assert all(p.poll() is None for p in clients)
            assert all(not c.failure for c in cards)
            try:
                a, b = api(), api(PLAYER)
            except (OSError, smoke.HTTPException):
                time.sleep(.5)
                continue
            if predicate(a, b):
                return a, b
            time.sleep(.55)
        raise TimeoutError("Check both UART logs and the last printed group states")

    def ready(a, b):
        return all(s["sendspin"]["running"] and s["audio"]["receiving"]
                   and s["lms"]["uptime"] >= 4 for s in (a, b))

    a, b = wait(ready, 105)
    hz, rate = (1370, 48000) if aac else (997, 44100)
    if aac:
        api(action="save", preset=1, name="Lab AAC", url=f"http://{smoke.HOST}:9000/second.aac")
        api(action="pick", preset=1)
        wait(lambda a, _: a["audio"]["station"] == "Lab AAC")
    cards[0].check_tone({}, hz, "leader", expected_rate=rate)
    cards[1].check_tone({}, 1543, "standby")
    print("Both players stream their private station", a["board"], b["board"])
    api(action="group", command="scan")
    a, b = wait(lambda lead, _: len(lead["group"]["peers"]) == 1)
    peer, = a["group"]["peers"]
    print("PASS automatic discovery. Host resources", a["lms"])
    mark = cards[1].mark()
    api(action="group", command="share", index=0, peer=peer)
    previous = None

    def started(lead, sink):
        nonlocal previous
        status = (lead["group"]["state"], sink["group"]["receiving"])
        if status != previous:
            print("Host and guest", status, lead["lms"]["ram"], lead["lms"]["psram"])
            previous = status
        if status[0] in ("Group ended", "Audio setup failed", "Player disconnected"):
            Path("failure.json").write_text(json.dumps([lead, sink], indent=2))
            raise AssertionError(status)
        return lead["group"]["sharing"] and sink["group"]["receiving"]

    a, b = wait(started)
    cards[1].check_tone(mark, hz, "shared", timeout=45, expected_rate=rate)
    cards[0].check_tone(cards[0].mark(), hz, "local", timeout=45, expected_rate=rate)
    a, b = api(), api(PLAYER)
    assert started(a, b) and b["audio"]["source"] == "sendspin"
    assert not b["sendspin"]["pairings"]
    Path("group.json").write_text(json.dumps([a, b], indent=2))
    print("PASS embedded host delivered", hz, "Hz to second guest over Sendspin")
    api(action="group", command="stop")
    wait(lambda lead, sink: not lead["group"]["sharing"] and not sink["group"]["receiving"]
         and sink["audio"]["source"] == "radio")
    cards[1].check_tone(cards[1].mark(), 1543, "independent")
    print("PASS sharing stopped and original stations restored")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--lab", type=Path, default=smoke.LAB)
    parser.add_argument("--images", type=Path, required=True, help="Contains the two virtual board directories")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--reverse", action="store_true", help="Make MnCast the host")
    parser.add_argument("--aac", action="store_true", help="Use 48 kHz AAC on the host")
    args = parser.parse_args()
    if not __debug__ or {n for _, n in socket.if_nameindex()} != {"lo"}:
        raise SystemExit("Require assertions and unshare -Urn")
    root, images, lab = args.output.resolve(), args.images.resolve(strict=True), args.lab.resolve(strict=True)
    sys.path.insert(0, str(lab / "esp-emu-src/tools"))
    from peripherals import Fixture
    root.mkdir(exist_ok=False, parents=True)
    boards = ["muse-luxe", "mangacast-wrover"]
    if args.reverse:
        boards.reverse()
    for board in boards:
        (root / board).mkdir()
        os.chdir(root / board)
        smoke.image(images / board / "virtual-4M.bin", board, False)
    os.chdir(root)
    for line in ["link set lo up"] + [op for i in range(2) for op in (
            f"tuntap add dev muse-{i} mode tap", f"addr add 10.89.{i}.1/24 dev muse-{i}",
            f"link set muse-{i} up")]:
        subprocess.run(["ip", *line.split()], check=True)
    tones = {LEADER: smoke.tone(997), PLAYER: smoke.tone(1543)}
    if args.aac:
        tones["aac"] = smoke.tone(1370, aac=True)

    class Stations(smoke.LabHTTP):
        def do_GET(self):
            aac = args.aac and self.path == "/second.aac" and self.client_address[0] == LEADER
            if not aac and (self.path != "/lab.mp3" or self.client_address[0] not in tones):
                self.send_error(404)
                return
            self.send_response(200)
            self.send_header("Content-Type", "audio/aac" if aac else "audio/mpeg")
            self.end_headers()
            audio = tones["aac" if aac else self.client_address[0]]
            try:
                while True:
                    for offset in range(0, len(audio), 2048):
                        self.wfile.write(audio[offset:offset+2048])
                        time.sleep(.025)
            except OSError:
                pass

    http = smoke.ThreadingHTTPServer((smoke.HOST, 9000), Stations)
    smoke.worker(http.serve_forever)
    smoke.worker(transport)
    smoke.worker(stream)
    cards = [Fixture(b == "muse-luxe") for b in boards]
    guests = []
    try:
        for i, board in enumerate(boards):
            port = 5604 + i
            cmd = [lab / "esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu",
                   "--chip", "esp32", "--firmware", "test.bin", "--psram-size", "4M",
                   "--net", f"tap,ifname=muse-{i},net=10.89.{i}.0/24", "--wifi-auth", "wpa2-psk",
                   "--wifi-ssid", smoke.SSID, "--wifi-password", smoke.PASSWORD,
                   "--cosim-tcp", f"127.0.0.1:{port}", "--batch-size", "30000", "--timeout", "360s"]
            with (root / board / "uart.log").open("xb") as log:
                guests.append(subprocess.Popen(cmd, cwd=root / board, stdin=subprocess.DEVNULL,
                                               stdout=log, stderr=subprocess.STDOUT))
            smoke.worker(lambda index=i, number=port: cards[index].attach(number))
        done = threading.Event()
        pacing = smoke.worker(lambda: pace(done, guests, cards))
        try:
            test(guests, cards, args.aac)
        finally:
            done.set()
            pacing.join(2)
    finally:
        for process in guests:
            if process.poll() is None:
                process.terminate()
            process.wait(timeout=12)


if __name__ == "__main__":
    main()
