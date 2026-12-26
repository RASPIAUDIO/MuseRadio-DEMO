"""Independent S/PDIF receiver for a MnCast ESP-EMU run. Never opens a physical pin."""
import json
from pathlib import Path
import subprocess
import threading
import time

import numpy as np
from cosim_tcp import wire

from peripherals import Fixture

FRAMES = 192
BYTES = 16  # 4 x 32-bit I2S words per S/PDIF stereo sample
RATES = {32000: 3, 44100: 0, 48000: 2, 88200: 8, 96000: 10, 176400: 12, 192000: 14}
RIGHT = {997: 1511, 1370: 2099}


def stereo_stations(http):
    """Distinguish a swapped channel pair from a valid stereo waveform."""
    for path, left, rate, codec in (
            ("/lab.mp3", 997, 44100, ["-write_xing", "0", "-id3v2_version", "0", "-f", "mp3"]),
            ("/second.aac", 1370, 48000, ["-c:a", "aac", "-f", "adts"])):
        right = RIGHT[left]
        source = f"aevalsrc=0.10*sin(2*PI*{left}*t)|0.10*sin(2*PI*{right}*t):s={rate}:d=5"
        http.audio[path] = subprocess.check_output([
            "ffmpeg", "-loglevel", "error", "-f", "lavfi", "-i", source,
            "-ac", "2", "-b:a", "128k", *codec, "-"
        ])


def decode(data, rate):
    """Check all halves of every cell. Input is complete 192-frame blocks, starting at B."""
    words = np.frombuffer(data, dtype="<u4").reshape(-1, FRAMES, 2, 2)
    assert len(words)
    # The DMA buffer has little-endian uint32_t values. The serializer
    # sends bit 31 first and two such values make up each subframe.
    wire_bytes = words.astype(">u4").view("u1")
    preambles = np.full((FRAMES, 2), 0xe4, dtype="u1")
    preambles[:, 0] = 0xe2
    preambles[0, 0] = 0xe8
    assert np.all(wire_bytes[..., 0] == preambles), "B/M/W order or 192-frame cadence"
    symbols = np.unpackbits(wire_bytes, axis=-1)
    assert not symbols[..., -1].any(), "no edge into preamble"
    assert np.all(symbols[..., 7:-1:2] != symbols[..., 8::2]), "missing BMC boundary"
    logical = symbols[..., 8::2] ^ symbols[..., 9::2]
    assert not logical[..., 24:26].any(), "unexpected validity or user flag"
    assert not np.bitwise_xor.reduce(logical, axis=-1).any(), "odd subframe parity"
    status = np.packbits(logical[..., 26], axis=1, bitorder="little")
    expected = np.zeros((24, 2), dtype="u1")
    expected[2] = [0x10, 0x20]
    expected[3] = RATES[rate]
    expected[4] = 0x0b
    assert np.all(status == expected), ("bad consumer status", status[0, :5].tolist())
    # Audio bits 4 through 27 are transmitted least significant bit first.
    # Preserve the original sign by left-aligning 24 bits in a signed word.
    decoded = np.zeros(logical.shape[:-1] + (4,), dtype="u1")
    decoded[..., 1:] = np.packbits(logical[..., :24], axis=-1, bitorder="little")
    return decoded.view("<i4").reshape(-1, 2)


class OpticalFixture(Fixture):
    def __init__(self):
        super().__init__(False)
        self.report = []

    def claims(self):
        # The co-simulator routes the data pad selected by the GPIO matrix.
        # Claim only TX4, never the ordinary PCM pin.
        return [wire.i2s_claim(4), *super().claims()[1:]]

    def _windows(self, mark, rate, frames, timeout):
        """Lock to a B preamble after startup, a seek or a rate change."""
        deadline = time.monotonic() + timeout
        detail = "no complete S/PDIF block"
        observed = 0
        count = (frames + FRAMES - 1) // FRAMES
        size = count * FRAMES * BYTES
        while time.monotonic() < deadline:
            if self.failure:
                raise RuntimeError(self.failure)
            fmt = self.transmit
            if fmt and abs(fmt[0] - rate*2) < 80 and fmt[1:] == (2, 32):
                data = self.buffers[fmt]
                end = len(data) // 4 * 4
                start = max(mark.get(fmt, 0), end-size-2*FRAMES*BYTES)
                if end > observed and end-start >= size:
                    observed = end
                    raw = bytes(data[start:end])
                    words = np.frombuffer(raw, dtype="<u4")
                    # An interior word can also happen to begin with 0xe8.
                    # Require the partner preamble in the second subframe.
                    index = np.flatnonzero(((words[:-2] >> 24) == 0xe8) &
                                           ((words[2:] >> 24) == 0xe4)) * 4
                    found = index[index + size <= len(raw)]
                    if not len(found):
                        detail = ("no B/W pair", [hex(int(n)) for n in words[-8:]])
                    else:
                        offset = int(found[-1])
                        clip = raw[offset:offset+size]
                        try:
                            samples = decode(clip, rate)
                        except AssertionError as exc:
                            detail = str(exc)
                        else:
                            detail = "carrier valid, waiting for expected audio"
                            yield fmt, clip, samples
            time.sleep(.18)
        if self.transmit:
            Path("tx4-failure.bin").write_bytes(self.buffers[self.transmit][-256*1024:])
        raise AssertionError(("TX4", rate, detail, self.mark()))

    def _record(self, label, fmt, clip, rate):
        prefix = f"{len(self.report)+1:02d}-{label}"
        Path(prefix + ".spdif").write_bytes(clip)
        blocks = len(clip) // (FRAMES * BYTES)
        self.report.append(dict(label=label, gpio=4, carrier_rate=fmt[0], rate=rate,
                                status_frequency=RATES[rate], blocks=blocks,
                                subframes=blocks * FRAMES * 2, parity_errors=0,
                                capture=prefix+".spdif"))
        Path("optical.json").write_text(json.dumps(self.report, indent=2))
        print("PASS GPIO4 S/PDIF", label, fmt[0], "Hz transport,", blocks,
              "blocks, 24-bit PCM, B/M/W, BMC, V/U/C and parity")

    def check_tone(self, mark, frequency, label, timeout=30, expected_rate=44100, seconds=1):
        if frequency in RIGHT:
            frequency = (frequency, RIGHT[frequency])
        need = int(np.ceil(expected_rate * seconds / 4096)) * 4096
        for fmt, clip, samples in self._windows(mark, expected_rate, need, timeout):
            # Reuse the same two-channel FFT test as the PCM path, strictly
            # after wire decoding. Test at the observed half-carrier rate.
            sink = Fixture(False)
            sink.save_screen = self.save_screen
            sink.buffers[(round(fmt[0]/2), 2, 32)] = samples.tobytes()
            try:
                sink.check_tone({}, frequency, label, timeout=.05,
                                expected_rate=expected_rate, seconds=seconds)
            except AssertionError:
                continue
            self._record(label, fmt, clip, expected_rate)
            return

    def check_mute(self, mark):
        rate = min(RATES, key=lambda x: abs(self.transmit[0] - x*2))
        for fmt, clip, samples in self._windows(mark, rate, rate//2, 20):
            if not samples.any():
                self._record("mute", fmt, clip, rate)
                print("PASS zero samples in both channels with S/PDIF carrier intact")
                return

    def check_settings(self, api, bridge):
        state = api()
        assert state["optical"] and state["optical_active"]
        bridge.http("/config.json", action="sound", optical=0)
        state = json.loads(bridge.http("/status.json"))
        assert not state["optical"] and state["optical_active"]
        bridge.http("/config.json", action="sound", optical=1)
        assert api()["optical"]
        print("PASS optical preference after cold boot and serial settings while active")


def select_optical(cmd, api, requests):
    """Enable optical via Wi-Fi on a disposable default boot and persist only the lab copy."""
    assert cmd[cmd.index("--firmware")+1] == "test.bin"
    assert not Path("test.bin").is_symlink()
    initial = Path("test.bin").read_bytes()
    default = Fixture(False)
    args = [str(x).replace("127.0.0.1:560", "127.0.0.1:561") for x in cmd]
    with Path("before-optical.log").open("xb") as trace:
        p = subprocess.Popen([*args, "--save-state"], stdin=subprocess.DEVNULL,
                             stdout=trace, stderr=subprocess.STDOUT)
        try:
            threading.Thread(target=default.attach, args=(5614,), daemon=True).start()
            deadline = time.monotonic() + 90
            while time.monotonic() < deadline:
                assert p.poll() is None and not default.failure
                if "/lab.mp3" in requests:
                    break
                time.sleep(.2)
            else:
                raise TimeoutError("MnCast setup boot")
            default.check_tone({}, 997, "before-optical")
            state = api()
            assert not state["optical"] and not state["optical_active"]
            api("/api/sound", expected=400, optical=2)
            api("/api/sound", expected=400, optical=1, volume=0)
            assert not api()["optical"]
            api("/api/sound", optical=1)
            state = api()
            assert state["optical"] and not state["optical_active"]
            default.check_tone(default.mark(), 997, "pending-optical")
        finally:
            if p.poll() is None:
                p.terminate()
            p.wait(timeout=12)
    saved = Path("test.bin").read_bytes()
    assert initial[:0x9000] == saved[:0x9000] and initial[0x10000:] == saved[0x10000:]
    assert initial[0x9000:0xd000] != saved[0x9000:0xd000]
    requests.clear()
    print("PASS optical via Wi-Fi, default TX26 still active until reboot")
