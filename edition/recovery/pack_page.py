"""Store the B63 System page as a zlib stream in the staged player only."""
from pathlib import Path
import subprocess
import tempfile
import zlib

from graphics.build import write, xtensa_gcc


def page_bytes(radio: Path) -> bytes:
    # Ask the firmware compiler to resolve all conditional literals, nested
    # includes and line endings, exactly as it does for the unpacked page.
    gcc = Path(xtensa_gcc())
    objcopy = gcc.with_name(gcc.stem.removesuffix('gcc') + 'objcopy' + gcc.suffix)
    with tempfile.TemporaryDirectory() as work:
        obj = Path(work) / 'page.o'
        binary = obj.with_suffix('.bin')
        subprocess.run([gcc, '-std=gnu++20', '-DENABLE_MUSE_LMS=1', '-fdata-sections',
                        '-I', radio, '-x', 'c++', '-c', '-o', obj, '-'], check=True,
                       input=b'#include "MuseSystemPage.h"\nconst char* page = museSystemPage;\n')
        subprocess.run([objcopy, '-O', 'binary', '-j', '.rodata.museSystemPage',
                        obj, binary], check=True)
        raw = binary.read_bytes()
    if not raw.endswith(b'\0') or raw.count(b'\0') != 1 or len(raw) < 2:
        raise ValueError('Expected one non-empty System HTML string')
    return raw


def pack(app: Path):
    radio = app / 'RadioV01'
    raw = page_bytes(radio)
    packed = zlib.compress(raw, 9)
    if zlib.decompress(packed) != raw:
        raise ValueError('System HTML round trip failed')
    rows = (packed[i:i+16] for i in range(0, len(packed), 16))
    data = ''.join('    0x' + row.hex(',').replace(',', ',0x') + ',\n' for row in rows)
    header = (f'constexpr size_t musePageBytes = {len(raw)};\n'
              'alignas(4) constexpr unsigned char musePageZ[] = {\n' + data + '};\n')
    write(radio / 'MusePackedPage.h', header.encode('ascii'))

    # prepare.py restores MuseSystemWeb.cpp on each stage. A leftover header
    # can never enable the packed route on an older build in the same tree.
    web = radio / 'MuseSystemWeb.cpp'
    source = web.read_bytes()
    flag = b'#define MUSE_PACKED_SYSTEM_PAGE 1\n'
    if not source.startswith(flag):
        write(web, flag + source)
    print(f'System HTML: {len(raw)} -> {len(packed)} bytes')
