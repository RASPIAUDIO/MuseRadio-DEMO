"""Coalesce identical read-only decoder tables in staged builds only.

For B62 each Tremor array becomes a declaration of the same-sized array in
audioI2S after checking every value. B63 also shares Opus header constants.
"""
import re
from pathlib import Path


def share_opus(app: Path):
    # Audio.cpp and LmsOgg.cpp both instantiate these same header definitions.
    # C++17 inline variables give each array one address across both users.
    opus = app / 'libraries/ESP32-audioI2S/src/opus_decoder'
    for file, names, expected in (
        ('celt_tables.h', r'mdct_twiddles960|fft_twiddles48000_960|fft_bitrev\d+', 6),
        ('silk_tables.h', r'silk_NLSF_(?:CB[12]|PRED|DELTA_MIN)_\w+|silk_LTP_gain_vq_[012]', 19),
    ):
        path = opus / file
        text = path.read_text(encoding='utf8')
        pattern = rf'^(?:static|inline)(?= const (?:int16_t|u?int8_t|kiss_twiddle_cpx) (?:{names})\[)'
        updated, count = re.subn(pattern, 'inline', text, flags=re.MULTILINE)
        if count != expected:
            raise ValueError(f'Unexpected Opus table set in {file}')
        if updated != text:
            path.write_text(updated, encoding='utf8')


def share(app: Path, number=62):
    if number >= 63:
        share_opus(app)
    decoder = app / 'libraries/ESP32-audioI2S/src/vorbis_decoder/lookup.h'
    tremor = app / 'third_party/cspot/cspot/bell/external/tremor'
    owner = decoder.read_text(encoding='utf8')
    pattern = r'((?:vwin|sincos_lookup)\d+)\[(\d+)\]\s*=\s*\{([^}]+)\};'
    ref = {n: (size, values) for n, size, values in
           re.findall(r'const int32_t ' + pattern, owner)}
    checked = set()

    def declare(match):
        name, size, data = match.groups()
        length, expected = ref[name]
        # Reject changes in the expressions, including a different X macro.
        vals = [v.strip() for v in expected.split(',') if v.strip()]
        actual = [v.strip() for v in data.split(',') if v.strip()]
        if (length != size or len(vals) != int(size) or name in checked or
                any(not re.fullmatch(r'0x[0-9A-Fa-f]+', v) for v in vals) or
                actual != [f'X({v})' for v in vals]):
            raise ValueError(f'Incompatible Vorbis table {name}')
        checked.add(name)
        return (f'#define {name} muse_shared_{name}\n'
                f'extern LOOKUP_T {name}[{size}];')

    if not re.search(r'define X\(n\) \(n\)\s*\n', (tremor/'os_types.h').read_text()):
        raise ValueError('Check the Tremor coefficient representation')
    updates = {}
    for file in ('window_lookup.h', 'mdct_lookup.h'):
        path = tremor/file
        data = re.sub(r'static LOOKUP_T ' + pattern, declare, path.read_text())
        updates[path] = ('#ifdef _LOW_ACCURACY_\n#error B62 needs 32-bit Vorbis tables\n#endif\n'
                         + data)
    if len(checked) != 10 or checked != ref.keys():
        raise ValueError('Missing Vorbis coefficient data')
    for name in sorted(checked):
        owner = owner.replace(f'const int32_t {name}[', f'#define {name} muse_shared_{name}\n'
                              f'extern "C" const int32_t {name}[')
    updates[decoder] = owner
    for path, data in updates.items():
        path.write_text(data, encoding='utf8')
