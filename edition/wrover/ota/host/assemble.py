"""Assemble a clean ESP-EMU WROVER Recovery image. No device I/O."""
import argparse
from binascii import crc32
from hashlib import sha256
from pathlib import Path
import struct

from cryptography.exceptions import UnsupportedAlgorithm

import release as ota
from release import require
from wrover.migrate import nvs


PLAYER = ota.FLASH - ota.PLAYER_MAX
LAYOUT = {"nvs": ota.SOURCE["nvs"], "otadata": (1, 0, 0xd000, 0x2000),
          "phy_init": ota.SOURCE["phy_init"], "factory": (0, 0, 0x10000, PLAYER-0x10000),
          "player": (0, 16, PLAYER, ota.PLAYER_MAX)}


def selection():
    # ESP-IDF esp_ota_select_entry_t. Sequence 1 selects ota_0. Only
    # ota_seq is covered by the CRC. The other selector sector stays erased.
    seq = struct.pack("<I", 1)
    return struct.pack("<4s20sII", seq, b"\xff"*20, 2, crc32(seq, 0xffffffff))


def settings(path, board):
    size = LAYOUT["nvs"][3]
    if path is None:
        return b"\xff" * size
    data = path.read_bytes()
    require(len(data) == size, "Expected exactly 16 KiB of converted test settings")
    require(data[-8192:] == b"\xff" * 8192, "Reserve two empty NVS pages for the player")
    values = nvs.read(data)
    require({ns for ns, _ in values} <= {"mw64", "muse_audio"}, "Unexpected NVS namespace")
    wifi = (values.get(("mw64", "ssid")), values.get(("mw64", "pass")))
    require(wifi in ((None, None), ("raspiaudio-lab", "emulation-only")),
            "Use the isolated emulator Wi-Fi fixture only")
    require(board == "mangacast-wrover" or ("mw64", "optical") not in values,
            "MnCast optical preference cannot be used on Luxe")
    return data


def assemble(assets, public, recovery, board, version, out, nvs_path=None):
    require(not out.exists(), "Use a new image path")
    player = (assets / f"{board}.bin").read_bytes()
    manifest = (assets / f"{board}.ota").read_bytes()
    origin = ota.verify(board, version, player, manifest, public)
    boot = (recovery / "bootloader.bin").read_bytes()
    table = (recovery / "partitions.bin").read_bytes()
    rescue = (recovery / "firmware.bin").read_bytes()
    require(len(boot) <= 0x7000 and len(rescue) <= LAYOUT["factory"][3], "Recovery image too large")
    ota.check_layout(table, LAYOUT)
    ota.check_image(boot)
    ota.check_image(rescue, b"mw_rescue")
    require(b"MW: Recovery" in rescue and (board + "\0").encode() in rescue and
            all((other + "\0").encode() not in rescue for other in ota.TARGETS if other != board),
            "Wrong Recovery model or firmware")
    require(ota.spki(public) in rescue, "Recovery trust key mismatch")
    require((b"10.89.0.1:8443" in rescue) == (origin == ota.FIXTURE),
            "Recovery and player disagree about the HTTPS fixture")
    require(f"{origin}/wrover-b%u/{board}.bin\0".encode() in rescue, "Wrong Recovery asset URL")

    image = bytearray(b"\xff" * ota.FLASH)
    for address, raw in [(0x1000, boot), (0x8000, table), (0x9000, settings(nvs_path, board)),
                         (0xd000, selection()), (0x10000, rescue), (PLAYER, player)]:
        image[address:address+len(raw)] = raw
    require(len(image) == ota.FLASH, "Image overflow")
    out.parent.mkdir(parents=True, exist_ok=True)
    with out.open("xb") as f:
        f.write(image)
    require(out.read_bytes() == image, "Virtual image readback failed")
    if origin == ota.FIXTURE:
        print("Isolated HTTPS fixture. Never publish this build.")
    print(f"ESP-EMU only, {board} B{version}, player at {PLAYER:#x}, {len(image)} bytes")
    print(f"SHA-256 {sha256(image).hexdigest()}")


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("--assets", type=Path, required=True, help="Verified .bin and .ota directory")
    cli.add_argument("--public", type=Path, required=True, help="External trusted P-256 public key")
    cli.add_argument("--recovery", type=Path, required=True, help="Trusted local Recovery build directory")
    cli.add_argument("--board", choices=ota.TARGETS, required=True)
    cli.add_argument("--version", type=int, required=True)
    cli.add_argument("--nvs", type=Path, help="Optional 16 KiB preconverted synthetic test NVS")
    cli.add_argument("--out", type=Path, required=True, help="New virtual flash image filename")
    args = cli.parse_args(argv)
    try:
        assemble(args.assets, ota.load_public(args.public), args.recovery,
                 args.board, args.version, args.out, args.nvs)
    except (ValueError, TypeError, OSError, UnsupportedAlgorithm) as exc:
        cli.error(str(exc))


if __name__ == "__main__":
    main()
