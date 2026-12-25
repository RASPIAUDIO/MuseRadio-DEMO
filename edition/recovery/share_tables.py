"""Coalesce the two copies of the Vorbis windows only in a staged B62 build.

The decoders retain their implementations. Each C array becomes a declaration
of the same-sized read-only array in audioI2S, after checking every value.
"""
import re
from pathlib import Path

def share(app: Path):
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
