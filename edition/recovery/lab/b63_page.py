"""Verify the packed settings page and optionally the image and HTTP/CDC captures."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import sys
import tempfile
import zlib

recovery = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(recovery))
from pack_page import pack, page_bytes


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--baseline', type=Path, help='B62 unpacked firmware.bin')
    parser.add_argument('--image', type=Path, help='B63 packed firmware.bin')
    parser.add_argument('--body', action='append', type=Path, default=[],
                        help='plain /system or /advanced response body, before USB client edits')
    args = parser.parse_args()
    radio = recovery.parent / 'targets/muse-radio/RadioV01'
    raw = page_bytes(radio)
    if args.baseline:
        assert args.baseline.read_bytes().count(raw) == 1, 'baseline page differs'

    with tempfile.TemporaryDirectory() as work:
        app = Path(work)
        staged = app / 'RadioV01'
        staged.mkdir()
        for name in ('MuseSystemPage.h', 'MuseStartupPage.h', 'MuseSystemWeb.cpp'):
            shutil.copyfile(radio / name, staged / name)
        pack(app)
        paths = (staged / 'MusePackedPage.h', staged / 'MuseSystemWeb.cpp')
        before = [p.read_bytes() for p in paths]
        pack(app)
        assert before == [p.read_bytes() for p in paths], 'packing twice changed the stage'
        header = before[0].decode('ascii')
        assert f'musePageBytes = {len(raw)};' in header
        packed = bytes.fromhex(''.join(re.findall(r'0x([\da-f]{2})', header)))
        assert len(packed) < len(raw) and zlib.decompress(packed) == raw
    if args.image:
        image = args.image.read_bytes()
        assert raw not in image and image.count(packed) == 1, 'unexpected page in firmware'
    for path in args.body:
        assert path.read_bytes() == raw[:-1], f'{path} differs from unpacked HTML'
    print(f'PASS {len(raw)-len(packed)} page bytes saved, {len(args.body)} captures, '
          f'HTML SHA-256 {hashlib.sha256(raw[:-1]).hexdigest()}')


if __name__ == '__main__':
    main()
