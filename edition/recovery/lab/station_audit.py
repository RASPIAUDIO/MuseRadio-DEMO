"""Opt-in live check of public factory stations. No device, microphone or audio files."""
import argparse
from array import array
from concurrent.futures import ThreadPoolExecutor
from http.client import HTTPConnection, HTTPSConnection
from pathlib import Path
import re
import subprocess
import time
from urllib.parse import urljoin, urlsplit

DATA = Path(__file__).resolve().parents[2] / "targets/muse-radio/RadioV01/data"


def sample(url, depth=0, hls=False):
    """Match the first GET in Audio.cpp. Strip ICY blocks before decoding."""
    if depth > 5:
        raise ValueError("too many redirects")
    target = urlsplit(url)
    if target.scheme not in ("http", "https") or not target.hostname or target.username:
        raise ValueError("unsupported redirect")
    client = HTTPSConnection if target.scheme == "https" else HTTPConnection
    conn = client(target.hostname, target.port, timeout=7)
    try:
        conn.putrequest("GET", target.path + ("?" + target.query if target.query else ""),
                        skip_accept_encoding=True)
        for value in ("1", "2"):
            conn.putheader("Icy-MetaData", value)
        conn.putheader("Pragma", "no-cache")
        conn.putheader("Cache-Control", "no-cache")
        conn.putheader("Range", "bytes=0-")
        conn.putheader("Accept", "*/*")
        conn.putheader("User-Agent", "VLC/3.0.21 LibVLC/3.0.21 AppleWebKit/537.36 (KHTML, like Gecko)")
        conn.putheader("Accept-Encoding", "identity;q=1,*;q=0")
        conn.putheader("Connection", "keep-alive")
        conn.endheaders()
        response = conn.getresponse()
        if response.status in (301, 302, 303, 307, 308):
            dest = response.getheader("Location")
            if not dest:
                raise ValueError("redirect without location")
            conn.close()
            return sample(urljoin(url, dest), depth + 1, hls)
        if response.status not in (200, 206):
            raise ValueError(f"HTTP {response.status}")
        interval = int(response.getheader("icy-metaint", "0"))
        if interval < 0:
            raise ValueError("invalid ICY interval")
        audio = bytearray()
        limit = 196608 if hls else 49152
        deadline = time.monotonic() + 15
        while len(audio) < limit and time.monotonic() < deadline:
            chunk = response.read(min(interval or limit, limit - len(audio)))
            if not chunk:
                break
            audio.extend(chunk)
            if interval and len(chunk) == interval:
                length = response.read(1)
                if not length:
                    break
                response.read(16 * length[0])
        if audio.startswith(b"#EXTM3U") and not hls:
            parts = [line for line in audio.decode().splitlines() if line and not line.startswith("#")]
            if not parts or b"#EXTINF" not in audio:
                raise ValueError("expected an HLS media playlist")
            conn.close()
            return sample(urljoin(url, parts[-2] if len(parts) > 1 else parts[0]), depth+1, True)
        return audio, hls
    finally:
        conn.close()


def probe(item):
    url, name = item
    try:
        data, hls = sample(url)
        result = subprocess.run(
            ["ffmpeg", "-nostdin", "-hide_banner", "-protocol_whitelist", "pipe",
             "-i", "pipe:0", "-ac", "1", "-ar", "16000", "-f", "s16le", "pipe:1"],
            input=data, capture_output=True, timeout=10)
        fmt = re.search(rb"Audio: (\w+).*?(\d+) Hz", result.stderr)
        pcm = array("h", result.stdout)
        if result.returncode or not fmt or len(pcm) < 6000 or max(map(abs, pcm)) < 8:
            raise ValueError("short, silent or undecodable sample")
        return True, f'{name} | {"HLS " if hls else ""}{fmt[1].decode()} {fmt[2].decode()} Hz | {len(pcm)/16000:.2f} s'
    except Exception as exc:
        return False, f"{name} | {type(exc).__name__} {str(exc)[:65]}"


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--jobs", type=int, default=3, choices=range(1, 7))
    args = parser.parse_args()
    names, links, catalog = [(DATA / part).read_text(encoding="utf-8").splitlines()
                             for part in ("nameS", "linkS", "radio_catalog.csv")]
    urls = dict(zip(links, names, strict=True))
    for row in catalog:
        name, _, _, url = row.split("|")
        urls[url] = name
    failed = 0
    with ThreadPoolExecutor(args.jobs) as pool:
        for ok, result in pool.map(probe, urls.items()):
            print("OK" if ok else "FAIL", result, flush=True)
            failed += not ok
    print(f"{len(links)} presets / {len(catalog)} catalog entries / {len(urls)-failed} of {len(urls)} URLs decoded")
    return int(bool(failed))


if __name__ == "__main__":
    raise SystemExit(main())
