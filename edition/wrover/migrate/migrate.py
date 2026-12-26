"""Build a fresh, board-specific WROVER settings partition. Offline files only."""
from argparse import ArgumentParser
from hashlib import sha256
import json
import os
from pathlib import Path
import re
import shlex
from struct import pack
import sys
import tempfile
from urllib.parse import urlsplit

from legacy import BOARDS, FS_START, LUXE, MN, PROTO, SIZE, identify, spiffs
import nvs
from nvs import cstring, require

PROFILES = (
    (0,)*10,
    (0, 0, 0, -1, 1, 0, -3, 0, 3, 0),
    (0, 0, 0, 1, 1, 0, -3, -1, 1, 0),
    (0, 0, -2, -3, 0, 1, 1, 1, 1, 0),
)
FACTORY_COUNT = 18


def credentials(dest, ssid, password):
    require(0 < len(ssid.encode()) <= 32 and len(password.encode()) <= 64
            and all(c.isprintable() for c in ssid+password),
            "unsupported Wi-Fi lengths")
    dest["mw64", "ssid"] = ssid
    if password:
        dest["mw64", "pass"] = password


def terminated(raw):
    require(isinstance(raw, bytes) and raw.endswith(b"\0") and not b"\0" in raw[:-1],
            "invalid credential field")
    return cstring(raw)


def presets(board, files, dest, report):
    def lines(name):
        data = files[name]
        require(data.endswith(b"\n"), "truncated station list")
        return [s.removesuffix("\r") for s in data[:-1].decode("utf-8").split("\n")]

    names, urls = lines("/nameS"), lines("/linkS")
    require(1 <= len(names) == len(urls) <= 100, "inconsistent station lists")
    # Two links in the original Muse Luxe example have trailing spaces.
    report["trimmed_urls"] = sum(url != url.strip(" ") for url in urls)
    urls = [url.strip(" ") for url in urls]
    for name, url in zip(names, urls):
        parsed = urlsplit(url)
        require(0 < len(name.encode()) <= 48 and len(url.encode()) <= 256
                and all(c.isprintable() for c in name+url) and name.strip()
                and url.startswith(("http://", "https://")) and parsed.hostname
                and parsed.username is None and parsed.port != 0
                and "\\" not in url and not any(c.isspace() for c in url),
                "invalid or unsupported station")
    require(all(re.fullmatch(rb"[0-9]{2}", files[key]) for key in ("/volume", "/station")),
            "invalid Simple Radio control values")
    selected, level = int(files["/station"]), int(files["/volume"])
    maximum = {LUXE: 33, MN: 21, PROTO: 15}[board]
    require(selected < len(names) and level <= maximum, "Simple Radio value out of range")
    if len(names) > FACTORY_COUNT:
        dest["mw64", "count"] = len(names)
    dest["mw64", "preset"] = selected
    dest["mw64", "volume"] = (100*level + maximum//2)//maximum
    for i, (name, url) in enumerate(zip(names, urls)):
        dest["mw64", f"name{i}"] = name
        dest["mw64", f"url{i}"] = url
    report["presets"] = len(names)


def radio(image, board, dest, report):
    source = nvs.read(image[0x9000:0xe000])
    files = spiffs(image[FS_START[board]:])
    known_files = {"/nameS", "/linkS", "/station", "/volume"}
    if board == MN:
        known_files.update(("/ssid", "/pwd"))
        require("/ssid" in files and "/pwd" in files, "missing MnCast Wi-Fi pair")
        credentials(dest, terminated(files["/ssid"]), terminated(files["/pwd"]))
    else:
        # Legacy IotWebConf prefix followed by five 33-byte words and 16+16+80
        # action fields. Never reuse the first two words (device and AP secret).
        eeprom = source.get(("eeprom", "eeprom"))
        require(isinstance(eeprom, bytes) and len(eeprom) == 281 and eeprom[:4] == b"muse",
                "unrecognized Muse EEPROM schema")
        credentials(dest, cstring(eeprom[70:103]), cstring(eeprom[103:136]))
        if eeprom[169:].rstrip(b"\0\xff"):
            report["backup_only"].append("saved_editor_fields")
    if files.keys() - known_files:
        report["backup_only"].append("extra_files")
    presets(board, files, dest, report)


def flag(value):
    require(isinstance(value, str) and value.lower() in ("1", "y", "0", "n"),
            "invalid legacy service flag")
    return int(value.lower() in ("1", "y"))


def squeeze(image, board, dest, report):
    wifi = nvs.read(image[0x9000:0xd000])
    settings = nvs.read(image[0x3f0000:])
    cfg = {key: value for (ns, key), value in settings.items() if ns == "config"}
    # I2S-4MFlash is shared by the Proto and MnCast. A generic app alone
    # cannot prove that the profile belongs to a MnCast.
    if board == LUXE:
        require(cfg.get("target") == "muse", "wrong Luxe profile")
    elif board == PROTO:
        require(cfg.get("dac_config") == "model=I2S,bck=5,ws=25,do=26,mute=21:0" and
                all(cfg.get(k, "") == "" for k in ("target", "rotary_config", "display_config",
                                                   "spdif_config", "i2c_config", "set_GPIO")),
                "unrecognized Muse Proto hardware profile")
    else:
        require(not cfg.get("target") and cfg.get("dac_config") ==
                "model=I2S,bck=5,ws=25,do=26,mute=33:0,sda=18,scl=23"
                and cfg.get("rotary_config") == "A=32,B=19,SW=0,volume,longpress"
                and cfg.get("display_config") ==
                "I2C,width=128,height=64,address=60,driver=SH1106,HFlip,VFlip",
                "unrecognized MnCast hardware profile")
    credentials(dest, terminated(wifi.get(("config", "ssid"))),
                terminated(wifi.get(("config", "password"))))
    handled = {"target", "autoexec", "autoexec1", "enable_airplay", "equalizer", "loudness",
               "dac_config", "rotary_config", "display_config", "spdif_config", "i2c_config", "set_GPIO"}
    if cfg.keys() - handled or any(ns != "config" for ns, key in settings):
        report["backup_only"].append("extra_settings")
    if any(ns == "aplist" and key != dest["mw64", "ssid"] for ns, key in wifi):
        report["backup_only"].append("secondary_networks")

    line = cfg.get("autoexec1")
    require(isinstance(line, str), "missing Squeezelite command")
    cmd = shlex.split(line)
    require(cmd and cmd[0] == "squeezelite", "unsupported Squeezelite command")

    options = {}
    i = 1
    while i < len(cmd):
        key = cmd[i]
        if key == "-W":
            i += 1
            continue
        require(key in ("-o","-n","-s","-d","-C","-b") and key not in options
                and i+1 < len(cmd) and not cmd[i+1].startswith("-"),
                "unsupported or ambiguous Squeezelite option")
        options[key] = cmd[i+1]
        i += 2
    if any(key in options and options[key] != value for key, value in
           (("-d","all=info"),("-C","30"),("-b","500:2000"))):
        report["backup_only"].append("decoder_options")
    server = options.get("-s", "")
    require(server == "" or re.fullmatch(r"[A-Za-z0-9][A-Za-z0-9.-]{0,62}", server),
            "unsupported LMS server")
    enabled = flag(cfg.get("autoexec"))
    name = options.get("-n", BOARDS[board])
    require(name.strip() and name.isprintable() and len(name.encode()) <= 63,
            "unsupported LMS name")
    dest["muse_audio", "lms1"] = pack("<B64s64s", enabled, name.encode(), server.encode())
    if "enable_airplay" in cfg:
        dest["muse_audio", "airplay2"] = flag(cfg["enable_airplay"])
    output = options.get("-o", "I2S").lower()
    require(output == "i2s" or (output == "spdif" and board == MN and
            cfg.get("spdif_config") == "bck=5,ws=25,do=4"), "unsupported legacy output")
    if board == MN:
        dest["mw64", "optical"] = int(output == "spdif")
    # Only an exact curve match with loudness off can select a target profile.
    eq = cfg.get("equalizer", "")
    require(isinstance(eq, str), "invalid equalizer data")
    bands = tuple(int(v) for v in re.split("[, :!]+", eq.strip(" ,:!"))) if eq else PROFILES[0]
    loudness = cfg.get("loudness", "0")
    require(len(bands) == 10 and all(-12 <= gain <= 12 for gain in bands)
            and isinstance(loudness, str) and re.fullmatch("[0-9]{1,3}", loudness)
            and int(loudness) <= 255, "unsupported equalizer or loudness setting")
    if bands in PROFILES and not int(loudness):
        dest["mw64", "profile"] = PROFILES.index(bands)
    else:
        dest["mw64", "profile"] = 4
        dest["mw64", "eqlegacy"] = pack("<10bBB", *bands, 1, int(loudness) > 0)
        report["normalized_loudness"] = int(loudness) > 0


def convert(image, board, *, allow_backup_only=False):
    firmware = identify(image, board)
    report = {"board": board, "firmware": firmware, "source_sha256": sha256(image).hexdigest(),
              "destination_offset": "0x9000", "emulator_only": True, "backup_only": []}
    values = {}
    if firmware == "radio":
        radio(image, board, values, report)
    else:
        squeeze(image, board, values, report)
    require(allow_backup_only or not report["backup_only"],
            "unmapped user settings, use --allow-backup-only to keep those only in the source")
    output = nvs.build(values)
    require(output[8192:] == b"\xff"*8192,
            "settings require more than two NVS pages, no presets were dropped")
    report.update(mapped_keys=len(values), destination_bytes=len(output))
    return output, report


def publish_new(path, data):
    """Atomically link the completed result without replacing any existing path."""
    tmp = None
    try:
        with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as f:
            tmp = Path(f.name)
            f.write(data)
            f.flush()
            os.fsync(f.fileno())
        os.link(tmp, path)
    finally:
        if tmp is not None:
            tmp.unlink(missing_ok=True)


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=BOARDS, required=True)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--allow-backup-only", action="store_true",
                        help="Acknowledge extra settings and files retained only in the original")
    args = parser.parse_args()
    try:
        require(args.source.is_file() and args.source.stat().st_size == SIZE,
                "expected a regular 4 MiB file")
        data, report = convert(args.source.read_bytes(), args.board, allow_backup_only=args.allow_backup_only)
        publish_new(args.output, data)
        print(json.dumps(report, sort_keys=True))
    except (ValueError, KeyError, OSError, TypeError) as error:
        # No SSID, URLs, credentials or filenames in console logs.
        message = "invalid input, inaccessible file or output already exists"
        if isinstance(error, nvs.Invalid):
            message = str(error)
        print("Conversion refused. " + message, file=sys.stderr)
        return 1
    return 0


if __name__ == "__main__":
    sys.exit(main())
