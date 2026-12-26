"""Offline release preparation for WROVER ESP-EMU images. No upload or key generation."""
import argparse
from functools import reduce
from hashlib import sha256
import json
from operator import xor
from pathlib import Path
import re
import struct
import sys

from cryptography.exceptions import InvalidSignature, UnsupportedAlgorithm
from cryptography.hazmat.primitives import hashes, serialization as ser
from cryptography.hazmat.primitives.asymmetric import ec

EDITION = Path(__file__).resolve().parents[3]
sys.path.insert(0, str(EDITION))
from firmware import decode_app, partition_table

TARGETS = {"muse-luxe": b"W64-LUXE", "mangacast-wrover": b"W64-MNCA", "muse-proto": b"W64-PROT"}
FLASH = 0x400000
PLAYER_MIN = 0x200000
PLAYER_MAX = 0x340000
# Input is the single-player ESP-EMU layout. Only its application is exported.
SOURCE = {"nvs": (1, 2, 0x9000, 0x4000), "phy_init": (1, 1, 0xf000, 0x1000),
          "player": (0, 0, 0x10000, 0x3f0000)}
MESSAGE = struct.Struct("<8sII32s")
SIGNATURE = struct.Struct("<B72s")
CHANNEL = "/RASPIAUDIO/MuseRadio-DEMO/releases/download"
BASE = "https://github.com" + CHANNEL
FIXTURE = "https://10.89.0.1:8443" + CHANNEL


def require(condition, reason):
    if not condition:
        raise ValueError(reason)


def check_version(version):
    require(type(version) is int and 64 <= version <= 999999, "Invalid numeric build version")


def spki(key):
    require(isinstance(key, ec.EllipticCurvePublicKey) and isinstance(key.curve, ec.SECP256R1),
            "Expected an ECDSA P-256 public key")
    return key.public_bytes(ser.Encoding.DER, ser.PublicFormat.SubjectPublicKeyInfo)


def load_public(path):
    raw = path.read_bytes()
    loader = ser.load_pem_public_key if raw.startswith(b"-----BEGIN") else ser.load_der_public_key
    public = loader(raw)
    spki(public)
    return public


def load_private(path, public):
    require(not path.resolve().is_relative_to(EDITION.parent), "Keep private keys outside the repository")
    data = path.read_bytes()
    if path.suffix.lower() == ".dpapi":
        import win32crypt
        data = win32crypt.CryptUnprotectData(data, None, None, None, 1)[1]
    key = ser.load_pem_private_key(data, password=None)
    require(isinstance(key, ec.EllipticCurvePrivateKey) and spki(key.public_key()) == spki(public),
            "Signing key does not match the specified public key")
    return key


def channel(blob, board):
    candidates = [base for base in (BASE, FIXTURE)
                  if f"{base}/wrover-updates/{board}.ota\0".encode() in blob]
    require(len(candidates) == 1, "Missing or ambiguous player update URL")
    return candidates[0]


def check_image(blob, project=None):
    require(len(blob) >= 112 and blob[0] == 0xe9 and blob[12:14] == bytes(2), "Expected an ESP32 image")
    if project:
        decode_app(blob, 0)
        require(blob[80:112].split(b"\0", 1)[0] == project, "Unexpected application project")
    require(blob[23] == 1 and sha256(blob[:-32]).digest() == blob[-32:], "Bad ESP image checksum")
    require(1 <= blob[1] <= 16, "Invalid ESP segment count")
    end, checksum = 24, 0xef
    for _ in range(blob[1]):
        require(end + 8 <= len(blob) - 32, "Truncated segment header")
        size = struct.unpack_from("<I", blob, end+4)[0]
        require(size % 4 == 0, "Unaligned ESP segment length")
        start = end + 8
        end = start + size
        require(end <= len(blob) - 32, "Truncated segment data")
        checksum = reduce(xor, memoryview(blob)[start:end], checksum)
    require((end // 16 + 1) * 16 + 32 == len(blob), "Unexpected data outside ESP segments")
    require(blob[-33] == checksum, "ESP segment checksum mismatch")


def check_player(blob, board, version, public):
    check_version(version)
    require(PLAYER_MIN <= len(blob) <= PLAYER_MAX,
            f"{board} player is {len(blob)} bytes (expected {PLAYER_MIN} to {PLAYER_MAX})")
    check_image(blob, b"muse_wrover_lab")
    require((board + "\0").encode() in blob and
            all((other + "\0").encode() not in blob for other in TARGETS if other != board),
            "Player board mismatch")
    versions = set(re.findall(rb"2\.0-squeezelite-b[0-9]+-wrover\0", blob))
    require(versions == {f"2.0-squeezelite-b{version}-wrover\0".encode()}, "Player version mismatch")
    markers = set(re.findall(rb"mwota:[a-z0-9-]+:[0-9]+\0", blob))
    require(markers == {f"mwota:{board}:{version}\0".encode()}, "Player OTA marker mismatch")
    require(spki(public) in blob, "Player does not contain the expected trust key")
    return channel(blob, board)


def read_player(images, board, public):
    folder = images / board
    meta = json.loads((folder / "bench.json").read_bytes())
    require(isinstance(meta, dict) and meta.get("board") == board and
            meta.get("chip") == "esp32" and meta.get("emulator_only") is True and
            meta.get("signed_ota") is True and
            meta.get("psram") == FLASH, f"{board} needs a matching ESP32 lab build")
    version = meta.get("version")
    check_version(version)
    size = meta.get("application_bytes")
    start = SOURCE["player"][2]
    require(type(size) is int and 0 < size <= SOURCE["player"][3] and
            meta.get("application_offset") == start and meta.get("application_free") == FLASH-start-size,
            "Wrong application range or free space")
    path = folder / "virtual-4M.bin"
    require(path.stat().st_size == FLASH, "Expected a 4 MiB virtual flash")
    raw = path.read_bytes()
    require(sha256(raw).hexdigest() == meta.get("virtual_flash_sha256"), "Virtual flash digest mismatch")
    check_layout(raw[0x8000:0x9000], SOURCE)
    require(raw[0x9000:start] == b"\xff" * (start-0x9000) and
            raw[start+size:] == b"\xff" * (FLASH-start-size), "Expected a fresh build with empty settings")
    blob = raw[start:start+size]
    require(sha256(blob).hexdigest() == meta.get("application_sha256"), "Application digest mismatch")
    origin = check_player(blob, board, version, public)
    require(meta.get("https_fixture") is (origin == FIXTURE), "Build and HTTPS channel disagree")
    return version, blob


def check_layout(raw, expected):
    require(32 <= len(raw) <= 0x1000 and not len(raw) % 32, "Invalid partition table size")
    table = partition_table(raw, FLASH)
    require({k: (v.kind, v.subtype, v.offset, v.size) for k, v in table.items()} == expected,
            "Unexpected virtual flash layout")


def sign(board, version, blob, key):
    message = MESSAGE.pack(TARGETS[board], version, len(blob), sha256(blob).digest())
    der = key.sign(message, ec.ECDSA(hashes.SHA256()))
    require(8 <= len(der) <= 72, "Invalid DER signature length")
    return message + SIGNATURE.pack(len(der), der)


def verify(board, version, blob, manifest, public):
    check_version(version)
    require(len(manifest) == MESSAGE.size + SIGNATURE.size, "Wrong manifest length")
    message = manifest[:MESSAGE.size]
    n, padded = SIGNATURE.unpack_from(manifest, MESSAGE.size)
    require(8 <= n <= 72 and not any(padded[n:]), "Invalid signature length or padding")
    try:
        public.verify(padded[:n], message, ec.ECDSA(hashes.SHA256()))
    except InvalidSignature:
        raise ValueError("Invalid manifest signature") from None
    target, revision, length, digest = MESSAGE.unpack(message)
    require(target == TARGETS[board] and revision == version, "Manifest target or revision mismatch")
    require(length == len(blob) and digest == sha256(blob).digest(), "Manifest does not describe this player")
    return check_player(blob, board, version, public)


def verify_folder(folder, boards, version, public):
    origins = set()
    for board in boards:
        blob = (folder / f"{board}.bin").read_bytes()
        manifest = (folder / f"{board}.ota").read_bytes()
        origin = verify(board, version, blob, manifest, public)
        origins.add(origin)
        require(len(origins) == 1, "Cannot mix a local HTTPS fixture and a GitHub build")
        if origin == FIXTURE:
            print("Isolated HTTPS fixture. Never publish this build.")
        print(f"Verified {board} B{version}, {len(blob)} bytes, {PLAYER_MAX-len(blob)} free")
        print(f"SHA-256 {sha256(blob).hexdigest()}")
        print(f"{origin}/wrover-b{version}/{board}.bin")
        print(f"{origin}/wrover-updates/{board}.ota")


def prepare(images, out, boards, public, private_path):
    require(not out.exists(), "Use a fresh output directory")
    players = {board: read_player(images, board, public) for board in boards}
    versions = {version for version, _ in players.values()}
    require(len(versions) == 1, "All selected builds must have the same version")
    require(len({channel(blob, board) for board, (_, blob) in players.items()}) == 1,
            "Cannot mix a local HTTPS fixture and a GitHub build")
    version, = versions
    private = load_private(private_path, public)
    files = {}
    for board, (_, blob) in players.items():
        manifest = sign(board, version, blob, private)
        verify(board, version, blob, manifest, public)
        files[f"{board}.bin"] = blob
        files[f"{board}.ota"] = manifest
    out.mkdir(parents=True, exist_ok=False)
    for name, payload in files.items():
        with (out / name).open("xb") as f:
            f.write(payload)
    verify_folder(out, boards, version, public)


def main(argv=None):
    cli = argparse.ArgumentParser(description=__doc__)
    commands = cli.add_subparsers(dest="command", required=True)
    pack = commands.add_parser("prepare", help="Extract, sign and verify the player assets")
    pack.add_argument("--images", type=Path, required=True, help="Directory containing the board directories")
    pack.add_argument("--key", type=Path, required=True, help="P-256 PEM or Windows user-protected .dpapi file")
    pack.add_argument("--out", type=Path, required=True, help="New directory for the .bin and .ota files")
    check = commands.add_parser("verify", help="Verify existing assets with the pinned public key")
    check.add_argument("--assets", type=Path, required=True)
    check.add_argument("--version", type=int, required=True)
    for mode in (pack, check):
        mode.add_argument("--public", type=Path, required=True, help="Trusted external public key, DER or PEM")
        mode.add_argument("--board", choices=TARGETS, help="Default is all three models")
    args = cli.parse_args(argv)
    boards = (args.board,) if args.board else tuple(TARGETS)
    try:
        public = load_public(args.public)
        if args.command == "prepare":
            prepare(args.images, args.out, boards, public, args.key)
        else:
            verify_folder(args.assets, boards, args.version, public)
    except (ValueError, TypeError, OSError, UnsupportedAlgorithm) as exc:
        cli.error(str(exc))
    print("Offline verification passed. No files published.")


if __name__ == "__main__":
    main()
