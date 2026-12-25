"""Read-only hardware soak. Start the preset first, then run with the radio's IP.

python radio_soak.py 192.168.1.50 --station FIP --minutes 60 > fip.jsonl
Add --hey-jarvis --volume 36 for a read-only B64 regression run.
While running, 'ota check' over the USB console exercises a release lookup.
Only selected counters are logged. No credentials, track data or sound.
"""
import argparse
import collections
import datetime
import http.client
import ipaddress
import json
import time
import urllib.request


def sample(status, station):
    a, net, ha = status["audio"], status["lms"], status["ha"]
    return dict(up=net["uptime"], rssi=net["rssi"], ram=net["ram"], psram=net["psram"],
                ram_min=net.get("ram_min"), ram_block=net.get("ram_block"),
                outside_pct=net.get("ram_outside_pct"), metadata_deferred=net.get("metadata_deferred"),
                artwork_deferred=net.get("artwork_deferred"), lms=net.get("connected"),
                sendspin=status.get("sendspin",{}).get("connected"),
                stopped=a.get("stopped",False), ha=ha["connected"], ota=status["update"], http=status["update_http"],
                volume=a.get("volume"), word=ha.get("word"), armed=ha.get("armed"),
                detecting=ha.get("detecting"), wake_drops=ha.get("wakeDrops"),
                source=a["source"], tuned=a["source"] == "radio" and a.get("station") == station,
                rate=a["output_rate"], buffer=a.get("radio_buffer_bytes"),
                missing=a.get("radio_missing_buffers"), short=a["short_writes"],
                gaps=a["buffer_events"], max_interval=a.get("radio_max_interval_ms"))


def issues(row, prev, elapsed, *, hey_jarvis=False, volume=None):
    if volume is not None and row["volume"] != volume:
        yield "volume_changed"
    if hey_jarvis:
        if row["word"] != 3 or not row["armed"] or not row["detecting"]:
            yield "jarvis_inactive"
        if row["wake_drops"] is None:
            yield "wake_counter_missing"
        elif prev and prev["wake_drops"] is not None and row["wake_drops"] > prev["wake_drops"]:
            yield "wake_drops"
    if not row["tuned"]:
        yield "source_changed"
    elif row.get("stopped"):
        yield "station_stopped"
    elif not row["rate"] or not row["buffer"]:
        yield "empty_audio"
    if prev:
        if row["up"] < prev["up"] or row["up"] - prev["up"] < elapsed - 2:
            yield "uptime_discontinuity"
        # USB and network receivers have their own counters. Only compare
        # two observations of the target station.
        if row["tuned"] and prev["tuned"]:
            for key in ("short", "missing", "gaps"):
                if row[key] is not None and prev[key] is not None and row[key] > prev[key]:
                    yield key
        if prev["ha"] and not row["ha"]:
            yield "ha_disconnected"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("ip", type=ipaddress.IPv4Address)
    parser.add_argument("--minutes", type=int, default=60)
    parser.add_argument("--station", default="FIP")
    parser.add_argument("--hey-jarvis", action="store_true", help="Require continuous local Hey Jarvis detection")
    parser.add_argument("--volume", type=int, help="Check the current volume without changing it")
    args = parser.parse_args()
    if args.minutes < 1:
        parser.error("Choose at least one minute")
    opener = urllib.request.build_opener(urllib.request.ProxyHandler({}))
    url = f"http://{args.ip}/api/system"
    start = due = last = time.monotonic()
    stop = start + args.minutes * 60
    counts = collections.Counter()
    previous = None
    good = 0
    while True:
        time.sleep(max(0, due - time.monotonic()))
        now = time.monotonic()
        record = {"time": datetime.datetime.now().astimezone().isoformat(timespec="seconds")}
        try:
            with opener.open(url, timeout=2) as response:
                row = sample(json.load(response), args.station)
            record.update(row)
            record["issues"] = list(issues(row, previous, now - last,
                                           hey_jarvis=args.hey_jarvis, volume=args.volume))
            previous, last = row, now
            good += 1
        except (OSError, http.client.HTTPException, ValueError, KeyError, TypeError, EOFError) as exc:
            record.update(error=type(exc).__name__, issues=["request_failed"])
        record["ms"] = round((time.monotonic() - now) * 1000)
        counts.update(record["issues"])
        print(json.dumps(record), flush=True)
        if now >= stop:
            break
        due = min(stop, max(due + 5, time.monotonic()))
    print(json.dumps(dict(samples=good, seconds=round(now-start), events=counts)), flush=True)
    return int(bool(counts))


if __name__ == "__main__":
    raise SystemExit(main())
