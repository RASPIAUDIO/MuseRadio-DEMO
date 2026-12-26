"""Make a synthetic legacy flash image from public code sections, never saved state."""
from argparse import ArgumentParser
import json
import os
from pathlib import Path
from struct import pack
import subprocess
import sys
import tempfile

import nvs
from legacy import BOARDS, FS_START, LUXE, MN, PROTO, SIZE, IMAGES, identify
from migrate import publish_new

HERE = Path(__file__).resolve().parent
SSID = "raspiaudio-lab"
PASSWORD = "emulation-only"
SERVER = "10.89.0.1"
BASE = "http://" + SERVER + ":9000/"


def release(root, board, firmware, serial=None):
    """Read only the bootloader, partition table and pinned app byte ranges."""
    product = {LUXE: "Luxe", MN: "Mncast", PROTO: "Proto"}[board]
    radio = firmware == "radio"
    folder = root/product/("Radio" if radio else "Squeezelite")
    data = bytearray(b"\xff"*SIZE)

    def transfer(offset, length):
        while length:
            if radio and board == MN:
                part, start = divmod(offset, 524288)
                path = folder / f"MangaRadio{part+1}.bin"
                take = min(length, 524288-start)
            else:
                start, take = offset, length
                path = folder/(product.lower()+"_"+("radio" if radio else "squeezelite")+".bin")
            with path.open("rb") as f:
                f.seek(start)
                chunk = f.read(take)
            nvs.require(len(chunk) == take, "truncated catalog part")
            data[offset:offset+take] = chunk
            offset += take
            length -= take

    transfer(0x1000, 0x8000)
    if radio and board == PROTO:
        # Reconstruct the catalog's app0 selection, leaving app1 entirely blank.
        data[0xe000:0xe004] = pack("<I", 1)
        data[0xe01c:0xe020] = pack("<I", nvs.crc(data[0xe000:0xe004]))
        data[0xf000:0xf004] = pack("<I", 0)
    transfer(0x10000, IMAGES[board, "radio" if radio else "recovery"][0])
    if firmware == "squeezelite":
        transfer(0x150000, IMAGES[board, firmware][0])
    elif not radio:
        n, digest = IMAGES[board, firmware]
        app = (serial/board/f"application-{digest[:16]}.bin").read_bytes()
        nvs.require(len(app) == n, "wrong application size")
        data[0x150000:0x150000+n] = app
    nvs.require(identify(data, board) == firmware, "wrong release")
    return data


def filesystem(files, spiffsgen, size=0xf0000):
    if not spiffsgen:
        roots = [Path(os.environ.get("IDF_PATH", ".")), Path.home()/".platformio/packages/framework-espidf",
                 Path.home()/"mncast-wrover-usb/esp-idf"]
        paths = [root/"components/spiffs/spiffsgen.py" for root in roots]
        spiffsgen = next((p for p in paths if p.is_file()), None)
    nvs.require(spiffsgen and spiffsgen.is_file(), "please provide --spiffsgen")
    with tempfile.TemporaryDirectory(dir=HERE) as name:
        work = Path(name)
        src = work/"source"
        src.mkdir()
        for key, value in files.items():
            (src/key).write_bytes(value)
        subprocess.run([sys.executable, "-B", str(spiffsgen), hex(size), str(src), str(work/"fs.bin")],
                       check=True)
        return (work/"fs.bin").read_bytes()


def make(root, board, firmware, spiffsgen=None, serial=None):
    data = release(root, board, firmware, serial)
    radio = firmware == "radio"
    src = HERE.parents[1]/"targets/muse-radio/RadioV01/data"
    custom = firmware.startswith("serial")
    presets = [{"name": n, "url": u} for n,u in zip(*( (src/key).read_text(encoding="utf-8").splitlines()
               for key in ("nameS","linkS")), strict=True)]
    nvs.require(len(presets) == 18, "unexpected target stations")
    wifi = {("lab_legacy","unused"): "must stay in backup"}
    if radio:
        # Exercise one more station than the 18 built-in defaults.
        rows = [("Lab", BASE+"lab.mp3"), ("Café", BASE+"lab.aac")]
        rows.extend((f"Station {i+1}", BASE+f"station{i+1}.mp3") for i in range(2, 19))
        files = {
            "nameS": "".join(n+"\n" for n,u in rows).encode(),
            "linkS": "".join(u+"\n" for n,u in rows).encode(),
            "station": b"00", "volume": {LUXE:b"12", MN:b"08", PROTO:b"06"}[board],
        }
        if board in (LUXE, PROTO):
            fields = ["Demo", "fake-lab-ap", SSID, PASSWORD, "30"]
            wifi["eeprom", "eeprom"] = b"muse"+b"".join(v.encode().ljust(33,b"\0") for v in fields)+bytes(112)
        else:
            files.update(ssid=SSID.encode()+b"\0", pwd=PASSWORD.encode()+b"\0")
        data[0x9000:0xe000] = nvs.build(wifi, 0x5000)
        offset = FS_START[board]
        data[offset:] = filesystem(files, spiffsgen, SIZE-offset)
        presets = [{"name": n, "url": u} for n,u in rows]
    else:
        wifi["config", "ssid"] = (SSID+"\0").encode()
        wifi["config", "password"] = (PASSWORD+"\0").encode()
        data[0x9000:0xd000] = nvs.build(wifi)
        settings = json.loads((HERE.parents[1]/"boards.json").read_text(encoding="utf-8"))["boards"][board]["settings"]
        output = "SPDIF" if board == MN else "I2S"
        settings.update(enable_airplay="1", autoexec="1", loudness="0",
                        autoexec1=f'squeezelite -o {output} -b 500:2000 -d all=info -C 30 -W -s {SERVER} -n "Lab legacy"',
                        equalizer="0,0,0,1,1,0,-3,-1,1,0")
        if custom:
            settings.update(equalizer="-3,1,2,-1,0,0,0,-3,1,0", loudness="7")
        data[0x3f0000:] = nvs.build({("config",k):v for k,v in settings.items()}, 0x10000)

    expected = dict(board=board, firmware=firmware,
                    volume={LUXE:36, MN:38, PROTO:40}[board] if radio else 30,
                    profile=0 if radio else (4 if custom else 2), preset=0, station=presets[0]["name"],
                    url=presets[0]["url"], presets=presets, optical=not radio and board==MN,
                    lms=dict(enabled=True, name=BOARDS[board] if radio else "Lab legacy",
                             server="" if radio else SERVER))
    return bytes(data), expected


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("--board", choices=BOARDS, required=True)
    parser.add_argument("--firmware", choices=("radio","squeezelite","serial","serial-old"), required=True)
    parser.add_argument("--catalog", type=Path, required=True, help="Local raspiaudio.github.io release tree")
    parser.add_argument("--serial", type=Path, help="Optional SerialConfig/firmware catalog for legacy USB apps")
    parser.add_argument("--spiffsgen", type=Path, help="ESP-IDF components/spiffs/spiffsgen.py")
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--expect", type=Path, help="Write synthetic expected B64 settings JSON")
    args = parser.parse_args()
    if args.firmware.startswith("serial") and (not args.serial or (args.board,args.firmware) not in IMAGES):
        parser.error("select an available board/serial version and specify --serial")
    image, expected = make(args.catalog, args.board, args.firmware, args.spiffsgen, args.serial)
    publish_new(args.output, image)
    if args.expect:
        publish_new(args.expect, (json.dumps(expected, indent=2)+"\n").encode())


if __name__ == "__main__":
    main()
