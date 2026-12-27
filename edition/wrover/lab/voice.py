"""Build the isolated MnCast prototype. Never writes to a device."""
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
    cli.add_argument("--version", type=int, default=68)
    cli.add_argument("--fixture", type=Path, help="Isolated HTTPS bench CA. Never install a fixture build.")
    profiles = cli.add_mutually_exclusive_group()
    profiles.add_argument("--bt-host", action="store_true", help="B69 Bluetooth receiver with full multiroom and PTT, without local neural inference")
    profiles.add_argument("--bt-guest", action="store_true", help="B69 Bluetooth receiver with local wake and guest multiroom only")
    profiles.add_argument("--bt-compact", action="store_true", help="B69 4 MiB Bluetooth player with guest multiroom and PTT, without local server or neural inference")
    args = cli.parse_args()
    if (args.bt_compact or args.bt_guest or args.bt_host) and args.version < 69:
        cli.error("Bluetooth requires B69 or newer")
    lab = args.directory.resolve()
    tag = lab / ".mncast-voice-only"
    if build.ROOT in (lab, *lab.parents) or (lab.exists() and not tag.is_file()):
        cli.error("Use a new directory outside the checkout")
    lab.mkdir(parents=True, exist_ok=True)
    tag.touch()
    board = "mangacast-wrover"
    # Apply overlays in a separate tree so an incremental build does not
    # briefly overwrite CMake or SDK defaults with the base profile.
    prepared=lab/"prep"
    product = build.stage(prepared, board, args.version, args.public, args.fixture)

    def replace(name, before, after):
        path = product / name
        data = path.read_text(encoding="utf-8")
        if data.count(before) != 1:
            raise RuntimeError(f"Unmatched B65 hook in {name}: {before}")
        build.write(path, data.replace(before, after).encode())

    if args.version >= 69:
        # PlatformIO derives the global C flags from the main component.
        # Keep C++ exceptions out of C-only SDK objects, as in native IDF builds.
        replace("app/CMakeLists.txt", "PRIVATE -fexceptions)",
                "PRIVATE $<$<COMPILE_LANGUAGE:CXX>:-fexceptions>)")
        replace("app/CMakeLists.txt", "REQUIRES airplay2", "REQUIRES bt airplay2")
        replace("app/CMakeLists.txt", "set(app_sources main.cpp", "set(app_sources MnBluetooth.cpp main.cpp")
        replace("platformio.ini", "-DMUSE_WROVER=1", "-DMUSE_WROVER=1\n    -DMNCAST_BT=1")
        build.write(product/"sdkconfig.defaults", (product/"sdkconfig.defaults").read_bytes()+
                    (HERE.parent/"bluetooth.defaults").read_bytes())
        profile = b"#pragma once\n"
        if args.bt_guest or args.bt_compact:
            profile += b"#define MN_BT_GUEST 1\n"
        if args.bt_compact or args.bt_host:
            profile += b"#define MN_BT_COMPACT 1\n"
        build.write(product/"app/MnBtProfile.h", profile)
        if not (args.bt_guest or args.bt_compact):
            import mn_server
            mn_server.configure(product/"network_audio_components/sendspin_server")
            import mn_tables
            data = mn_tables.stage(product/"lib/ESP32-audioI2S/src")
            build.write(product/"app/MnTables.inc", mn_tables.emit(data).encode())
            replace("app/main.cpp", "void setup() {",
                    '#include "MnTables.inc"\nvoid setup() {\n  mnDecodeTables();')
    wake = "network_audio_components/muse_wake"
    build.tree(build.MUSE/wake, product/wake)
    replace("CMakeLists.txt", "foreach(item airplay2", "foreach(item muse_wake airplay2")
    replace("app/CMakeLists.txt", "REQUIRES ", "REQUIRES muse_wake ")
    replace("platformio.ini", "-DAUDIO_ENABLE_I2S_RX=0",
            "-DAUDIO_ENABLE_I2S_RX=1\n    -DMNCAST_VOICE=1")
    replace("app/Board.h", "DIN = -1,", "DIN = 35,")
    replace("sdkconfig.defaults", "CONFIG_LOG_DEFAULT_LEVEL_WARN=y", """CONFIG_LOG_DEFAULT_LEVEL_ERROR=y
CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT=y
CONFIG_COMPILER_OPTIMIZATION_CHECKS_SILENT=y
# CONFIG_ESP_ERR_TO_NAME_LOOKUP is not set""")
    replace(wake+"/wake.cpp", "nullptr,okay_nabu,hey_mycroft,hey_jarvis,stop",
            "nullptr,nullptr,nullptr,hey_jarvis,nullptr")
    replace(wake+"/wake.cpp", "if (!next) return true;",
            "if (!next) return true;\n    if (next != 3) return false;")
    # Keep the hot arena in internal memory on ESP32 classic. Leave room
    # for the player, and fail closed if there is no contiguous space.
    replace(wake+"/wake.cpp", "constexpr size_t bytes=40960;", "constexpr size_t bytes=28672;")
    replace(wake+"/wake.cpp", "16,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT",
            "16,bytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT")
    replace(wake+"/wake.cpp", "int a=mainModel.infer(features), b=stopModel.infer(features);",
            "int a=mainModel.infer(features), b=stopModel.infer(features);\n        vTaskDelay(1);")
    if args.fixture and args.version >= 69:
        # A lab image has a local CA, no public endpoints and fails release checks.
        build.write(product/"app/BtStimulus.inc",(HERE/"bt_pcm.inc").read_bytes())
        replace("app/MnBluetooth.cpp", "bool command(const char* cmd) {",
                '#include "BtStimulus.inc"\nbool command(const char* cmd) {\n'
                '  if(!strncmp(cmd,"lab",3)) return simulate(cmd);\n'
                '  if(!strcmp(cmd,"pair")) return false;')
    if args.fixture:
        # Only in the isolated lab tree. Exercise the real metadata task
        # while a second HTTPS client checks the signed manifest.
        replace("app/main.cpp", "feedId=RadioFrance::identify(url.c_str()).id;",
                'feedId=url.endsWith("/second.aac")?"7":RadioFrance::identify(url.c_str()).id;')
        replace("app/main.cpp", "next=millis()+(ok && track.ttl<20?track.ttl:20)*1000+300;",
                "next=millis()+1000;")
        replace("app/MnTracks.h", "https://api.radiofrance.fr/", "https://10.89.0.1:8443/")
        replace("app/MnTracks.h", '#include "esp_crt_bundle.h"', '#include "WTrust.h"')
        replace("app/MnTracks.h", "cfg.crt_bundle_attach=esp_crt_bundle_attach;",
                'cfg.cert_pem=fixtureCA; cfg.common_name="github.com";')
    build.tree(prepared/"targets", lab/"targets")
    product=lab/"targets/muse-radio"
    env = os.environ.copy()
    env.pop("SPOTIFY_SECRET", None)
    env["PLATFORMIO_BUILD_DIR"] = str(lab / "build")
    subprocess.run([sys.executable, "-m", "platformio", "run", "--disable-auto-clean",
                    "-e", build.ENV], cwd=product, env=env, check=True)
    out = lab / "build" / build.ENV
    build.package(out, lab, board, args.version, args.public, args.fixture)
    spare = 0x340000 - (out / "firmware.bin").stat().st_size
    print(f"B{args.version} physical player slot spare bytes:", spare)
    if spare < 0:
        raise SystemExit("Bench image exceeds the OTA slot")


if __name__ == "__main__":
    main()
