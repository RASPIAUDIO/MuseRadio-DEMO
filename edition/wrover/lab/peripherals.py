"""Co-simulate only external pins and observe actual ESP32 I2S and I2C traffic."""
from collections import defaultdict
from queue import SimpleQueue
import time
import wave

import numpy as np
from cosim_tcp import wire
from cosim_tcp.device import Device, Session


class Fixture(Device):
    phrases = None
    rx = None
    speak = False
    silent = False

    def set_voice(self, paths):
        items = []
        for path in paths:
            with wave.open(str(path), "rb") as wav:
                assert wav.getparams()[:3] == (1, 2, 16000)
                items.extend([np.zeros(16000, dtype="<i2"), np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2")])
        self.phrases = np.concatenate(items)
        self.begin = None

    def __init__(self, luxe, proto=False):
        super().__init__(None)
        assert not (luxe and proto)
        self.luxe = luxe
        self.proto = proto
        self.mncast = not (proto or luxe)
        self.switch = 12 if luxe else 0
        self.inputs = (0,) if proto else (32, 19, self.switch, 34 if luxe else 21)
        self.out = None if self.mncast else 21
        self.address = None if proto else 0x10 if luxe else 0x3c
        self.level = None
        self.commands = SimpleQueue()
        self.writes = []
        self.page = self.column = 0
        self.display = bytearray(1024)
        self.transmit = None
        self.buffers = defaultdict(bytearray)
        self.failure = None

    def claims(self):
        claims = [wire.i2s_claim(26,35 if self.phrases is not None else None)]
        if self.address is not None:
            claims.append(wire.i2c_claim(self.address, 23, 18))
        claims.append(wire.gpio_claim(sum(1 << pin for pin in self.inputs),
                                      1 << self.out if self.out is not None else 0))
        return claims

    def attach(self, port=5604):
        try:
            for _ in range(120):
                try:
                    session = Session(port, [self], name="wrover-audio")
                    break
                except OSError:
                    time.sleep(.05)
            else:
                raise TimeoutError("Co-simulation port never opened")
            session.run()
        except BaseException as e:
            self.failure = repr(e)

    def start(self, now):
        for pin in self.inputs:
            self.bus.drive(pin, True)

    def tick(self, now):
        if self.rx and now >= self.since:
            rate, channels, bits = self.rx
            due = (now - self.since + 15_000_000) * rate // 1_000_000_000
            if due > self.sent:
                k = np.arange(self.sent, due)
                pcm = np.zeros((len(k), 2), dtype="<i4")
                if self.silent:
                    self.begin = None
                elif self.speak:
                    if self.begin is None:
                        self.begin = self.sent
                    pcm[:,self.slot] = self.phrases[((k-self.begin)*16000//rate)%len(self.phrases)].astype("<i4") << 16
                else:
                    self.begin = None
                    pcm[:,self.slot] = (np.sin(2*np.pi*400*k/rate)*5000).astype("<i4") << 16
                self.bus.send(wire.i2s_in(pcm.tobytes()))
                self.sent = due
        if not self.commands.empty():
            action = self.commands.get()
            if action == "remote":
                # Active-low marks at the demodulator output, Squeezebox VOL+.
                widths = [9_000_000, 4_500_000]
                for shift in range(31, -1, -1):
                    widths.extend((560_000, 1_690_000 if 0x7689807f & (1 << shift) else 560_000))
                self.bus.send(wire.pulse_drive(now+4_000_000, 21, 0, widths+[560_000]))
                return
            for delay, pin, high in action:
                self.bus.drive(pin, high, now + delay * 1_000_000)

    def click(self):
        self.commands.put([(4, self.switch, False), (184, self.switch, True)])

    def louder(self):
        assert not self.proto
        if self.luxe:
            self.commands.put([(4, 19, False), (184, 19, True)])
        else:
            self.commands.put([(4, 19, False), (104, 32, False), (204, 19, True), (304, 32, True)])

    def next_preset(self):
        assert self.proto
        self.commands.put([(4, 0, False), (1350, 0, True)])

    def check_amp(self, enabled):
        assert self.out == 21
        deadline = time.monotonic() + 6
        while self.level != enabled:
            if time.monotonic() > deadline:
                raise TimeoutError(f"GPIO21 did not reach {enabled}, got {self.level}")
            time.sleep(.025)

    def gpio(self, pin, level):
        if pin == self.out:
            self.level = level

    def jack(self, inserted):
        self.commands.put([(4, 34, not inserted)])
        deadline = time.monotonic() + 6
        while self.level == inserted:
            if time.monotonic() > deadline:
                raise TimeoutError("No matching Luxe jack-sense amplifier transition")
            time.sleep(.025)

    def i2c(self, t):
        if t.write:
            self.writes.append(t.write)
            # SH1106 page address, high column, low column, then data
            # fragments. Only the middle 128 of 132 columns are visible.
            if self.mncast and len(t.write) == 4 and t.write[0] == 0 and 0xb0 <= t.write[1] < 0xb8:
                self.page = t.write[1] & 7
                self.column = ((t.write[2] & 15) << 4) + (t.write[3] & 15) - 2
            elif self.mncast and t.write[0] == 0x40:
                base = 128 * self.page + self.column
                body = t.write[1:]
                if 0 <= self.column <= 128 - len(body):
                    self.display[base:base+len(body)] = body
                self.column += len(body)
        return True, bytes(t.read_len)

    def i2s_format(self, receive, rate, channels, bits):
        if receive and self.phrases is not None:
            assert channels == 2 and bits == 32
            self.rx, self.since, self.sent, self.begin = (rate, channels, bits), self.bus.now, 0, None
        if not receive:
            self.transmit = rate, channels, bits

    def i2s_out(self, pcm):
        if self.transmit:
            self.buffers[self.transmit].extend(pcm)

    def check_board(self):
        writes = list(self.writes)
        if self.proto:
            self.check_amp(True)
            assert not writes
            print("PASS Muse Proto GPIO21 amplifier enabled")
        elif self.luxe:
            assert self.level, (self.out, self.level)
            assert b"\x00\x80" in writes and b"\x19\x00" in writes, writes[:20]
            assert b"\x2e\x1e" in writes and b"\x2f\x1e" in writes
            print("PASS Luxe ES8388 reset and DAC unmute, amplifier enabled")
        else:
            assert any(w.startswith(b"\x00\xae") for w in writes), writes[:8]
            data = [w[1:] for w in writes if w.startswith(b"\x40")]
            assert sum(map(len, data)) >= 1024 and any(any(w) for w in data)
            print("PASS MnCast SH1106 commands and nonblank frame")

    def mark(self):
        return {fmt: len(pcm) for fmt, pcm in list(self.buffers.items())}

    def check_mute(self, mark):
        deadline = time.monotonic() + 15
        while time.monotonic() < deadline:
            fmt = self.transmit
            rate, channels, bits = fmt
            width = bits // 8
            count = rate * channels * width // 2
            buf = self.buffers[fmt]
            if len(buf) > mark.get(fmt, 0) + count and not any(buf[-count:]):
                print("PASS digital mute on both I2S slots")
                return
            time.sleep(.15)
        raise AssertionError("Did not observe 0.5 s of digital silence at volume 0")

    def save_screen(self, label):
        if not self.mncast:
            return
        from PIL import Image
        sides = np.frombuffer(bytes(self.display), dtype="u1").reshape(8, 1, 128)
        frame = np.unpackbits(sides, axis=1, bitorder="little").reshape(64, 128) * 255
        Image.fromarray(frame).resize((512, 256), Image.Resampling.NEAREST).save(label + ".png")

    def check_tone(self, mark, frequency, label, timeout=30, expected_rate=44100, seconds=1):
        """Require a contiguous stretch of stereo audio from the right source.

        Use independent short FFTs. This checks both channel content and duration
        without making phase assumptions at the start of an I2S capture.
        """
        deadline = time.monotonic() + timeout
        last = {}
        window = np.hanning(4096)
        while time.monotonic() < deadline:
            if self.failure:
                raise RuntimeError(self.failure)
            for fmt, buf in list(self.buffers.items()):
                rate, channels, bits = fmt
                if channels != 2 or abs(rate - expected_rate) > 40 or bits not in (16, 32):
                    continue
                start = mark.get(fmt, 0)
                width = bits // 8
                blocks = int(np.ceil(seconds * rate / 4096))
                size = blocks * 4096 * channels * width
                first = max(start, len(buf) - 4 * size)
                pcm = bytes(buf[first:])
                if len(pcm) < size:
                    continue
                frames = np.frombuffer(pcm[:len(pcm)//(4096*channels*width)*(4096*channels*width)],
                                       dtype="<i%d" % width).reshape(-1, 4096, channels)
                bins = np.abs(np.fft.rfft(frames * window[None, :, None], axis=1))
                center = np.clip(bins.argmax(axis=1), 1, 2047)
                # Quadratic interpolation around the dominant Hann-windowed bin.
                left, middle, right = [np.take_along_axis(bins, (center+d)[:, None, :],
                                                        axis=1)[:, 0, :] for d in (-1, 0, 1)]
                divisor = left - 2*middle + right
                correction = np.divide(.5*(left-right), divisor, out=np.zeros_like(divisor),
                                       where=divisor != 0)
                peak = (center + correction) * (rate / 4096)
                # The dominant bin must carry appreciable signal in both slots.
                ok = (abs(peak - frequency) < 4) & (bins.max(axis=1) > 4096*(1 << (bits-16)))
                last[fmt] = peak[-1].round(1).tolist()
                streak = np.convolve(ok.all(axis=1).astype(int), np.ones(blocks, int), 'valid')
                if streak.max() != blocks:
                    continue
                j = int(streak.argmax())
                with wave.open(label + ".wav", "wb") as wav:
                    wav.setparams((2, width, rate, 0, "NONE", "NONE"))
                    wav.writeframes(frames[j:j + blocks].tobytes())
                hz = peak[j:j + blocks].mean(axis=0).round(1).tolist()
                self.save_screen(label)
                print("PASS I2S", label, fmt, "requested", frequency, "peaks", hz)
                return
            time.sleep(.25)
        raise AssertionError((label, frequency, last, self.mark(), self.level, len(self.writes)))
