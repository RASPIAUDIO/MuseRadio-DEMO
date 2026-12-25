"""Check both complete I2S streams from b56_pair.py, offline. Requires numpy/scipy.

Use non-periodic speech. A continuous sine is too ambiguous for delay measurement.
Results are relative to the guests' simulated boot clocks, not measured acoustic latency.
"""

from pathlib import Path
import json
import struct
import sys

import numpy as np
from scipy import signal


def output(path, rate):
    points, chunks = [], []
    with path.open("rb") as f:
        while header := f.read(32):
            sim, _, hz, channels, bits, size = struct.unpack("<QQIIII", header)
            pcm = f.read(size)
            assert len(pcm) == size
            if hz != rate:
                continue
            block = np.frombuffer(pcm, dtype="<i" + str(bits // 8))[::channels]
            chunks.append(block)
            points.append((sim / 1e9, len(block)))
    time, count = np.asarray(points).T
    return np.concatenate(chunks).astype(float), time, count.cumsum()


def window(out, at, frames):
    samples, times, indices = out
    i = round(np.interp(at, times, indices))
    return samples[i : i + frames]


def lag(leader, peer, at, rate):
    # Compare one second with a +/-100 ms search. Normalize per offset so
    # a louder syllable in a neighbouring window cannot win by level alone.
    span = rate // 10
    x = window(leader, at, rate)
    y = window(peer, at - span / rate, rate + 2 * span)
    if len(x) != rate or len(y) != rate + 2 * span or min(np.std(x), np.std(y)) < 10:
        return None
    x = x - x.mean()
    y = y - y.mean()
    cs = np.cumsum(np.r_[0.0, y * y])
    energy = np.maximum(cs[rate:] - cs[:-rate], 0)
    denom = np.maximum(np.linalg.norm(x) * np.sqrt(energy), 0.01)
    corr = signal.correlate(y, x, "valid") / denom
    best = int(corr.argmax())
    return ((best - span) * 1000 / rate, float(corr[best]))


def report(path):
    rows = [json.loads(line) for line in (path / "load.jsonl").read_text().splitlines()]
    for number in sorted({s.get("session", 1) for s in rows}):
        playing = [
            s
            for s in rows
            if s.get("session", 1) == number
            and s["group"]["state"] == "Sharing"
            and s["sink"].get("playing")
            and s["sink"]["time_synced"]
            and s["group"].get("channels","Mono / Mono") == "Mono / Mono"
            and (s["sink"]["paired_connection"] or "auto_discovery" in s["group"])
        ]
        final = rows[-1]["group"]
        assert playing and not final["active"] and final["state"] in ("Off", "Player disconnected")
        assert all(
            not r["group"]["failures"] and not r["sink"]["diagLosses"] for r in playing
        )
        rate = playing[0]["group"]["rate"]
        first, last = (item["a"]["uptime"] for item in (playing[0], playing[-1]))
        leader = output(path / "leader.trace", rate)
        player = output(path / "player.trace", rate)
        results = [lag(leader, player, t, rate) for t in range(first + 2, last - 1)]
        matches = [abs(d[0]) for d in results if d is not None and d[1] >= 0.75]
        assert len(matches) >= max(5, len(results) * 0.6), (len(matches), len(results))
        median, p95 = np.percentile(matches, [50, 95])
        print(
            f"Session {number}, {rate} Hz, {len(matches)}/{len(results)} matched windows, "
            f"absolute lag median {median:.2f} ms, P95 {p95:.2f} ms, max {max(matches):.2f} ms"
        )
        for side in ["a", "b"]:
            points = {row[side]["uptime"]: row[side] for row in playing}.values()

            def mean(key):
                return np.mean([s[key] for s in points if s[key] is not None])

            def low(key):
                return min(s[key] for s in points)

            print(
                f"{side}: CPU {mean('cpu0'):.1f}/{mean('cpu1'):.1f} %, free internal "
                f"{mean('ram'):.0f} B, minimum sampled {low('ram')} B, low water "
                f"{low('ram_min')} B, PSRAM free {mean('psram'):.0f} B"
            )
        assert median < 5 and p95 < 8, "Timing outside the emulation target"


if __name__ == "__main__":
    report(Path(sys.argv[1]))
