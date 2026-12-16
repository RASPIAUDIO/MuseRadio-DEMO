"""Read-only preflight for an r35 application update on a Muse Radio S3."""
from argparse import ArgumentParser
from hashlib import sha256
from pathlib import Path

BIN = Path(__file__).resolve().parents[1] / "bin"
TABLE_SHA256 = "6ed3f374362892d679d9fb124348e0713a77996a612ca14b17c61bb902129446"


def main():
    parser = ArgumentParser(description=__doc__)
    parser.add_argument("table", type=Path, help="0xC00 bytes read from address 0x8000")
    args = parser.parse_args()
    table = args.table.read_bytes()
    if sha256(table).hexdigest() != TABLE_SHA256:
        parser.error("Partition table does not match the r35 preview. Stop before flashing.")
    app = (BIN / "MuseRadio-S3-r35-app.bin").read_bytes()
    expected = (BIN / "MuseRadio-S3-r35-SHA256SUMS.txt").read_text().split()[0]
    if sha256(app).hexdigest() != expected:
        parser.error("Application checksum mismatch.")
    if not 24 <= len(app) <= 0x400000 or app[0] != 0xE9 or app[12:14] != b"\x09\x00":
        parser.error("Expected an ESP32-S3 application within the 4 MiB slot.")
    print("PASS - matching partition table and r35 ESP32-S3 application at 0x400000")


if __name__ == "__main__":
    main()
