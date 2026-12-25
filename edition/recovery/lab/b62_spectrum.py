"""Measure a running Muse without changing settings or accessing audio.

Use the spectrum page, a playing radio station and an armed local wake word.
Only timing, memory and error counters are reported. This test assumes a
local network and a short run, so 32-bit counters can wrap at most once.
"""
import argparse
import json
from statistics import median
import time
from urllib.request import urlopen


def poll(host):
    start = time.monotonic()
    with urlopen(f"http://{host}/api/system", timeout=4) as response:
        state = json.load(response)
    sample = {"at": (start + time.monotonic()) / 2}
    for section, fields in (
        ("display", "screen menu lvgl_frames lvgl_fft lvgl_spectrum lvgl_busy_us lvgl_misses"),
        ("audio", "station volume source stopped radio_missing_buffers short_writes buffer_events"),
        ("lms", "uptime cpu0 cpu1 ram"),
        ("ha", "word detecting wakeDrops aecBlocks"),
    ):
        for field in fields.split():
            sample[field] = state[section][field]
    return sample


def report(rows):
    first, last = rows[0], rows[-1]
    seconds = last["at"] - first["at"]

    def delta(k):
        return (last[k] - first[k]) % (1 << 32)

    if any(b["uptime"] < a["uptime"] for a, b in zip(rows, rows[1:])):
        raise ValueError("Radio restarted during sampling")
    for row in rows:
        if (row["screen"] != "on" or row["menu"] or row["source"] != "radio"
                or row["stopped"] or not row["detecting"]
                or any(row[k] != first[k] for k in ("station", "volume", "word"))):
            raise ValueError("Radio playback, screen or wake detection changed")
    print(f"{len(rows)} samples over {seconds:.2f} seconds")
    for key in ("lvgl_frames", "lvgl_fft", "lvgl_spectrum"):
        print(f"{key}  {delta(key)}  {delta(key)/seconds:.2f}/s")
    print(f"Render time including preemption  {delta('lvgl_busy_us') / seconds / 10000:.2f}%")
    for key in ("cpu0", "cpu1", "ram"):
        print(key, "median", median(r[key] for r in rows))
    print("AEC blocks", delta("aecBlocks"))
    errors = {key: delta(key) for key in (
        "radio_missing_buffers", "short_writes", "buffer_events", "wakeDrops", "lvgl_misses")}
    print("New errors", errors)
    if any(errors.values()) or not delta("lvgl_fft") or not delta("lvgl_spectrum"):
        raise SystemExit("Check spectrum activity and counters")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("host", help="Muse IPv4 address or local hostname")
    parser.add_argument("--samples", type=int, default=31)
    args = parser.parse_args()
    if not 2 <= args.samples <= 901:
        parser.error("Choose between 2 and 901 samples")
    samples = []
    for _ in range(args.samples):
        if samples:
            time.sleep(max(0, samples[-1]["at"] + 2 - time.monotonic()))
        samples.append(poll(args.host))
    report(samples)
