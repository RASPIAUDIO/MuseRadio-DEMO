"""Layouts and exact ESP images accepted by the standalone conversion tool."""
from hashlib import sha256
from struct import unpack_from

from nvs import cstring, require, u32

LUXE = "muse-luxe"
MN = "mangacast-wrover"
PROTO = "muse-proto"
BOARDS = {LUXE: "Muse Luxe", MN: "MnCast", PROTO: "Muse Proto"}
SIZE = 0x400000
FS_START = {LUXE: 0x310000, MN: 0x310000, PROTO: 0x290000}
# The Proto release has two slots. Its OTA records explicitly select app0.
PROTO_APP0 = "f94c5d786a7a8fab06ac5d10e33bf37711a6697636dc037559ea19cc410a17f0"
# Whole partition sectors from the ESP32 loader releases, including their MD5.
TABLES = {
    "radio": "cae3add663467fc75d0457948ecc8496e4ec19745802f3d589f052617d281a89",
    "proto-radio": "8edc409c4d09a6ac4cb2b3029ad9aaf2edcd2c5e0e89137861b1018a7d21ee15",
    "squeezelite": "25c337c86433425d21e351e5e5b4ab45abce2895063226b3267d7ff0f11743ba",
}
# Exact bytes through the embedded ESP image digest. The SerialConfig lab
# applications are updates on top of the original Squeezelite layout.
IMAGES = {
    (PROTO, "radio"): (1215248, "958c5952447076b9950315127c678f39820430f8357c6bfcf59b0e5454cae40c"),
    (PROTO, "recovery"): (1298480, "ddb394dcf37173764ad0bb1a73ad2e39235b4687c7b7d84ccf2c3470e90c491d"),
    (PROTO, "squeezelite"): (2718688, "0078c002eb3ad2e32687a2e36ec788737a11046b4bfed44cbb0e3c8aa08ce13d"),
    (LUXE, "radio"): (1339760, "7b62c87dd3976347479bb4eb10a1ab8ee1b36c41e089d97c52eccabe7177c76c"),
    (MN, "radio"): (1082928, "740d71fb03ad4a998f4016dbe0ab8aef5fcfcb4ba56b1980738e0e71d228f6f7"),
    (LUXE, "recovery"): (1300912, "d1658812869f23c88d51fc16db652197dc26e638821bba4641eb2e6bf9f90164"),
    (MN, "recovery"): (1301760, "7994eef9ef01870e3124c54b439693564322e8f6cb7d3b3401f53551467c5732"),
    (LUXE, "squeezelite"): (2217440, "e073ce71f8e3ec1d9559a49747a2afe1d28da9ecc5319a13119b3aab3f99403a"),
    (MN, "squeezelite"): (2644464, "1cee7030c5e04c425af12c114b66b42e05fe9c721c0a10ff5afdefa2e10570ee"),
    (LUXE, "serial"): (2673952, "5ed2f46a4d70698a2cebefb753bb69195231db39749af70ad6f2a4b71f6f5a79"),
    (MN, "serial"): (2672816, "01d145c977d068959574aedecd9349d7da9788fd6980c8d452c8357a458e8979"),
    (MN, "serial-old"): (2672816, "d8b62f60beafe1635502ba32aba014e277037dcc326a85e7312cda1621c5dfd5"),
}
for variant in ("serial", "serial-old"):
    IMAGES[PROTO, variant] = IMAGES[MN, variant]


def identify(image, board):
    require(board in BOARDS and len(image) == SIZE, "expected a supported board and a 4 MiB image")
    table = sha256(image[0x8000:0x9000]).hexdigest()
    require(table in TABLES.values(), "unknown or damaged partition table")

    def matches(name, offset):
        size, digest = IMAGES[board, name]
        return sha256(image[offset:offset+size]).hexdigest() == digest

    if table != TABLES["squeezelite"]:
        require(table == TABLES["proto-radio" if board == PROTO else "radio"],
                "Simple Radio layout does not match the requested board")
        if board == PROTO:
            require(sha256(image[0xe000:0x10000]).hexdigest() == PROTO_APP0,
                    "unrecognized Proto boot selection")
        require(matches("radio", 0x10000), "wrong board or unsupported Simple Radio application")
        return "radio"
    require(matches("recovery", 0x10000), "unsupported Squeezelite recovery")
    for name in ("squeezelite", "serial", "serial-old"):
        if (board, name) in IMAGES and matches(name, 0x150000):
            return name
    require(False, "wrong board or unsupported Squeezelite application")


def spiffs(fs):
    """Read the small flat files used by the Arduino builds.

    ESP32 uses 4 KiB blocks, 256-byte pages, 32-byte names and 16-bit page
    numbers. Trust a file only if every reference agrees with its lookup page
    and object/span header. There is no payload checksum in this filesystem.
    """
    require(len(fs) in (0xf0000, 0x170000), "unexpected SPIFFS size")
    headers, indexes = {}, {}
    for block in range(len(fs)//4096):
        base = block*4096
        magic = unpack_from("<H", fs, base+252)[0]
        require(magic == (0x0429 ^ (len(fs)//4096-block)), "bad SPIFFS block magic")
        for slot in range(15):
            obj = unpack_from("<H", fs, base+slot*2)[0]
            if obj in (0, 0xffff):
                continue
            page = block*16+slot+1
            start = page*256
            actual, span, flags = unpack_from("<HHB", fs, start)
            require(actual == obj and flags == (0xf8 if obj & 0x8000 else 0xfc),
                    "damaged or unfinished SPIFFS page")
            headers[page] = (obj, span)
            if obj & 0x8000 and span == 0:
                name = cstring(fs[start+13:start+45])
                require(name not in indexes and fs[start+12] == 1, "invalid SPIFFS file index")
                indexes[name] = (start, obj ^ 0x8000)
    require(set(indexes) >= {"/nameS", "/linkS", "/station", "/volume"},
            "missing Simple Radio files")
    require(not {"/trn", "/trl"}.intersection(indexes), "unfinished preset edit")
    # Old Arduino images can have 0 or 4 metadata bytes, aligned or packed.
    candidates = []
    for first in (45, 46, 49, 50):
        files, pages = {}, set()
        for name, (start, obj) in indexes.items():
            n = u32(fs, start+8)
            if n == 0xffffffff:
                n = 0
            count = (n+250)//251
            if count*2 > 256-first:
                break
            parts = []
            for span in range(count):
                ref = unpack_from("<H", fs, start+first+span*2)[0]
                if headers.get(ref) != (obj, span) or ref in pages:
                    break
                pages.add(ref)
                parts.append(fs[ref*256+5:ref*256+256])
            if len(parts) != count:
                break
            files[name] = b"".join(parts)[:n]
        if len(files) == len(indexes) and len(pages)+len(indexes) == len(headers):
            candidates.append(files)
    require(len(candidates) == 1, "unsupported or inconsistent SPIFFS index")
    return candidates[0]
