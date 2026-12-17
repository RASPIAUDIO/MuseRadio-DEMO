"""Monitor one continuous LMS test track on a Muse, without storing audio or metadata."""
import argparse
import ctypes
import http.client
import ipaddress
import json
import os
from pathlib import Path
import statistics
import time

def sample(ip):
    c = http.client.HTTPConnection(ip, 80, timeout=4)
    start = time.monotonic()
    try:
        c.request("GET", "/api/system")
        r = c.getresponse()
        if r.status != 200: raise ValueError(r.status)
        body = json.loads(r.read(16384))
    finally:
        c.close()
    player, audio = body["lms"], body["audio"]
    row = {k: player[k] for k in ("connected", "paused", "uptime", "ram", "psram", "elapsed_ms", "cpu0", "cpu1", "rssi", "underruns")}
    row.update({k: audio.get(k) for k in ("source", "codec", "input_rate", "output_rate", "short_writes")})
    row["timestamp"] = time.time()
    row["query_ms"] = round((time.monotonic()-start)*1000)
    return row

def report(rows):
    if not rows: return {}
    elapsed = rows[-1]["elapsed_ms"] - rows[0]["elapsed_ms"]
    actual = rows[-1]["t"] - rows[0]["t"]
    result = dict(samples=len(rows), seconds=round(actual,2), playback_ms=elapsed,
                  difference_ms=round(actual*1000-elapsed),
                  resets=sum(b["uptime"] < a["uptime"] for a,b in zip(rows, rows[1:])),
                  worst_delay_ms=round(max(((b["t"]-a["t"])*1000-(b["elapsed_ms"]-a["elapsed_ms"]) for a,b in zip(rows,rows[1:])),default=0)))
    for k in ("ram", "psram", "cpu0", "cpu1", "rssi", "query_ms"):
        vals = [r[k] for r in rows]
        result[k] = {"min":min(vals),"median":statistics.median(vals),"max":max(vals)}
        if actual>1800 and k in ("ram","psram"):
            first = [r[k] for r in rows if 300<=r["t"]<900]
            last = [r[k] for r in rows if actual-600<=r["t"]]
            if first and last: result[k]["median_change"] = statistics.median(last)-statistics.median(first)
    for k in ("underruns","short_writes"):
        result[k] = max(r[k] for r in rows)-rows[0][k]
    return result

def run(args):
    rows = []
    errors = 0
    start = time.monotonic()
    next_sample = start
    with args.output.open("x", encoding="utf8") as f:
        while True:
            time.sleep(max(0,next_sample-time.monotonic()))
            t = time.monotonic()
            next_sample = t+args.interval
            try:
                row = sample(args.ip)
            except (OSError,ValueError,KeyError,http.client.HTTPException) as exc:
                errors+=1
                print(json.dumps({"t":t-start,"error":type(exc).__name__}),file=f,flush=True)
                if time.monotonic()-start>args.seconds+30 or not rows or t-start-rows[-1]["t"]>50:raise
                continue
            row["t"] = (t+time.monotonic())/2-start
            rows.append(row)
            print(json.dumps(row),file=f,flush=True)
            valid = row["source"]=="squeezelite" and row["connected"] and not row["paused"] and row["codec"]=="FLAC" and row["input_rate"]==row["output_rate"]==args.rate
            if len(rows)>1 and (row["uptime"]<rows[-2]["uptime"] or row["elapsed_ms"]<=rows[-2]["elapsed_ms"]):
                valid=False
            if not valid: raise RuntimeError("Playback stopped, changed format or restarted")
            if len(rows)%120==1: print("Monitor",len(rows),round(row["t"]),row["elapsed_ms"],row["underruns"],row["short_writes"],flush=True)
            if row["t"]-rows[0]["t"]>=args.seconds:break
    result = report(rows)
    result["missed_requests"]=errors
    print(json.dumps(result,indent=2),flush=True)
    if result["resets"] or result["underruns"] or result["short_writes"] or result["worst_delay_ms"]>1000 or errors:
        raise SystemExit("Review telemetry for gaps")

if __name__=="__main__":
    p=argparse.ArgumentParser()
    p.add_argument("ip",type=lambda s:str(ipaddress.IPv4Address(s)))
    p.add_argument("output",type=Path)
    p.add_argument("--rate",type=int,default=48000)
    p.add_argument("--seconds",type=int,default=28800)
    p.add_argument("--interval",type=float,default=10)
    args=p.parse_args()
    if args.interval<1 or args.seconds<1: p.error("Expected positive duration and interval >= 1 s")
    if os.name=="nt": ctypes.windll.kernel32.SetThreadExecutionState(0x80000001)
    try: run(args)
    finally:
        if os.name=="nt": ctypes.windll.kernel32.SetThreadExecutionState(0x80000000)
