"""Stage an isolated MnCast bench image. Does not access any serial port."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import build


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("directory", type=Path)
    cli.add_argument("--public", type=Path, required=True)
    args = cli.parse_args()
    lab = args.directory.resolve()
    tag = lab / ".mncast-memory-only"
    if build.ROOT in (lab, *lab.parents) or (lab.exists() and not tag.is_file()):
        cli.error("Use a new directory outside the checkout")
    lab.mkdir(parents=True, exist_ok=True)
    tag.touch()
    board = "mangacast-wrover"
    product = build.stage(lab, board, 64, args.public)
    app = product / "app"
    build.write(app / "MemoryProbe.h", (HERE / "MemoryProbe.h").read_bytes())
    main = app / "main.cpp"
    text = main.read_text(encoding="utf-8")
    for anchor, extra in [
        ("#include <esp_heap_caps.h>", '\n#include "MemoryProbe.h"'),
        ("Serial.begin(115200);", "\n  MemoryProbe::begin();"),
        ('cJSON_AddNumberToObject(l,"psram",ESP.getFreePsram());', "\n  MemoryProbe::report(root);")
    ]:
        if text.count(anchor) != 1:
            raise RuntimeError(f"Unmatched bench hook {anchor}")
        text = text.replace(anchor, anchor + extra)
    build.write(main, text.encode())
    defaults = product / "sdkconfig.defaults"
    build.write(defaults, defaults.read_bytes() + b"\nCONFIG_SPIRAM_BANKSWITCH_ENABLE=y\nCONFIG_SPIRAM_BANKSWITCH_RESERVE=1\n")
    env = os.environ.copy()
    env.pop("SPOTIFY_SECRET", None)
    env["PLATFORMIO_BUILD_DIR"] = str(lab / "build")
    subprocess.run([sys.executable, "-m", "platformio", "run", "--disable-auto-clean",
                    "-e", build.ENV], cwd=product, env=env, check=True)
    out = lab / "build" / build.ENV
    build.package(out, lab, board, 64, args.public)
    spare = 0x340000 - (out / "firmware.bin").stat().st_size
    print("B64 player bytes left with probe:", spare)
    if spare < 0:
        raise SystemExit("Bench image exceeds the OTA slot")


if __name__ == "__main__":
    main()
