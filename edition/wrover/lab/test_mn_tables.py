"""Verify the PSRAM copy against the compiler's native table literals."""
from pathlib import Path
import re
import subprocess
import tempfile

import mn_tables

source = Path(__file__).resolve().parents[2] / "targets/muse-radio/libraries/ESP32-audioI2S/src"
with tempfile.TemporaryDirectory() as work:
    root = Path(work)
    headers = ("vorbis_decoder/lookup.h","aac_decoder/libfaad/tables.h")
    raw = ""
    for h in headers:
        (root/h).parent.mkdir(parents=True, exist_ok=True)
        (root/h).write_bytes((source/h).read_bytes())
        raw += (root/h).read_text(encoding="utf-8")
    data = mn_tables.stage(root)
    src = "#define EXT_RAM_BSS_ATTR\n#include <cassert>\n" + mn_tables.emit(data)
    checks = []
    for name in data:
        body = re.search(r"\b" + name + r"\[\w+\] = (\{[^}]+\});", raw)[1]
        typ = "float" if name == "iq_table" else "int32_t"
        src += f"static const {typ} orig_{name}[] = {body};\n"
        checks.append(f"""static_assert(sizeof(orig_{name})==sizeof(mn_{name}));
            assert(!memcmp(orig_{name},mn_{name},sizeof(orig_{name})));""")
    src += "int main() {mnDecodeTables();\n" + "\n".join(checks) + "\n}\n"
    (root/"check.cpp").write_text(src)
    subprocess.run(["g++", "-std=c++17", "-O2", "-fsanitize=undefined,address", "-no-pie",
                    "check.cpp","-o","check"],cwd=root,check=True)
    subprocess.run([root/"check"],check=True)
    print("PASS 5 tables byte-identical,",sum(map(len,data.values())),"packed bytes")
