"""Verify the actual I2S output, including the decoder, delay, EQ and speaker mix.

Generate a synthetic diagnostic input with ffmpeg -f lavfi -i
"aevalsrc=0.1*sin(2*PI*487*t)|0.1*sin(2*PI*1183*t):s=48000:d=12"
-codec:a libmp3lame -b:a 192k stereo.mp3. Run this script on a pair capture
directory containing both orientations, each held for at least 6 seconds.
"""
import json
from pathlib import Path
import sys

import numpy as np
from b56_compare import output, window


def check(path):
    rows = [json.loads(line) for line in (path / "load.jsonl").read_text().splitlines()]
    signals = [output(path / (k + ".trace"), 48000) for k in ("leader", "player")]
    for route, sides in (("Left / Right", (487, 1183)), ("Right / Left", (1183, 487))):
        times = sorted({
            r["a"]["uptime"] for r in rows
            if r["group"]["channels"] == route and r["group"]["state"] == "Sharing"
            and r["sink"]["playing"] and r["sink"]["time_synced"]
        })
        assert len(times) >= 4, (route, times)
        for signal, expected, name in zip(signals, sides, ("host", "listener")):
            ratios = []
            for t in range(times[0] + 2, times[-1]):
                frames = window(signal, t, 48000)
                assert len(frames) == 48000 and np.std(frames) > 10
                fft = np.abs(np.fft.rfft(frames * np.hanning(len(frames))))
                def peak(hz):
                    return max(fft[hz - 10 : hz + 11])
                assert abs(fft.argmax() - expected) <= 10
                other = sum(sides) - expected
                ratios.append(20 * np.log10(peak(expected) / max(peak(other), 1)))
            assert len(ratios) >= 2 and min(ratios) > 25, (name, ratios)
            print(f"PASS {route} {name} {expected} Hz, worst separation {min(ratios):.1f} dB")


if __name__ == "__main__":
    check(Path(sys.argv[1]))
