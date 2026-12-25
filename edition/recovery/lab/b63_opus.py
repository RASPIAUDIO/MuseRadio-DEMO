"""Compare all 25 Opus lookup tables in B62 and B63 firmware.elf (pyelftools)."""
import argparse
from collections import defaultdict
from pathlib import Path
import re

from elftools.elf.elffile import ELFFile


def tables(path):
    found = defaultdict(list)
    with path.open('rb') as stream:
        elf = ELFFile(stream)
        section = elf.get_section_by_name('.flash.rodata')
        data = section.data()
        for symbol in elf.get_section_by_name('.symtab').iter_symbols():
            # B62's fft_bitrev120 has C++ internal linkage.
            name = re.sub(r'^_ZL\d+', '', symbol.name)
            if not re.fullmatch(r'mdct_twiddles960|fft_twiddles48000_960|fft_bitrev\d+|'
                                r'silk_NLSF_(?:CB[12]|PRED|DELTA_MIN)_\w+|silk_LTP_gain_vq_[012]', name):
                continue
            start = symbol['st_value'] - section['sh_addr']
            end = start + symbol['st_size']
            assert 0 <= start < end <= len(data), f'{name} outside flash rodata'
            found[name].append(data[start:end])
    return found


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('baseline', type=Path)
    parser.add_argument('candidate', type=Path, nargs='?')
    args = parser.parse_args()
    before = tables(args.baseline)
    assert len(before) == 25, 'unexpected B62 table set'
    for name, copies in before.items():
        assert len(copies) == 2 and copies[0] == copies[1], f'{name} not duplicated in B62'
    size = sum(len(copies[0]) for copies in before.values())
    print(f'B62 has two identical copies of {len(before)} Opus tables ({size} bytes per set)')
    if args.candidate:
        after = tables(args.candidate)
        assert before.keys() == after.keys(), 'different Opus table set'
        for name, copies in before.items():
            assert after[name] == copies[:1], f'{name} changed or still duplicated'
        print(f'PASS one identical set in B63, {size} bytes saved')


if __name__ == '__main__':
    main()
