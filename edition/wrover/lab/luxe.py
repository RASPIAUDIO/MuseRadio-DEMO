"""Build the isolated Muse Luxe voice profile. Never writes to a device."""
import argparse
import os
from pathlib import Path
import subprocess
import sys

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE.parent))
import build


def tune_echo(product):
    # Keep the WROVER Luxe budget separate from the S3 and MnCast builds.
    name = Path("network_audio_components/muse_wake/Echo.h")
    text = (build.MUSE/name).read_text(encoding="utf-8")
    for before, after in (("taps=112", "taps=32"), ("12:5)==0", "36:15)==0"),
                          ("peakAt+18", "peakAt+9")):
        if text.count(before)!=1:
            raise RuntimeError("Review updated echo filter: "+before)
        text=text.replace(before,after)
    build.write(product/name,text.encode())


def tune_stack(product):
    p=product/"network_audio_components/muse_wake/wake.cpp"
    text=p.read_text(encoding="utf-8")
    start='  if (xTaskCreatePinnedToCoreWithCaps(worker,"local-wake",16384,nullptr,3,&task,0,caps)==pdPASS) return true;'
    if "Reserve the interpreter arena" in text:return
    if text.count(start)!=1:raise RuntimeError("Review updated wake task")
    extra="""  // Reserve the interpreter arena before trying the faster stack.
  constexpr unsigned fast=MALLOC_CAP_8BIT|MALLOC_CAP_INTERNAL;
  if(!mainModel.mem) mainModel.mem=(uint8_t*)heap_caps_aligned_alloc(16,28672,fast);
  if(mainModel.mem && heap_caps_get_free_size(fast)>51000 &&
      xTaskCreatePinnedToCoreWithCaps(worker,"local-wake",12288,nullptr,3,&task,0,fast)==pdPASS) return true;
"""
    build.write(p,text.replace(start,extra+start).encode())


def main():
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("directory", type=Path)
    cli.add_argument("--public", type=Path, required=True)
    cli.add_argument("--version", type=int, default=66)
    cli.add_argument("--bluetooth", action="store_true", help="Build the Bluetooth Classic receiver with guest Multiroom")
    args = cli.parse_args()
    if args.bluetooth and args.version < 67:
        cli.error("Use --version 67 or later for Bluetooth")
    lab = args.directory.resolve()
    tag = lab / ".luxe-voice-only"
    if build.ROOT in (lab, *lab.parents) or (lab.exists() and not tag.is_file()):
        cli.error("Use a new directory outside the checkout")
    lab.mkdir(parents=True, exist_ok=True)
    tag.touch()
    board = "muse-luxe"
    # Keep CMake and SDK defaults stable between incremental builds and
    # never reuse an SDK configured for another radio profile.
    profile=lab/".luxe-profile"
    requested="bluetooth" if args.bluetooth else "voice"
    if profile.exists() and profile.read_text()!=requested:
        cli.error("Use a new directory when switching between Bluetooth and voice-only builds")
    if not profile.exists() and (lab/"build").exists() and args.bluetooth and not (lab/"targets/muse-radio/app/MnBtProfile.h").exists():
        cli.error("Use a fresh directory for the Bluetooth SDK")
    profile.write_text(requested)
    prepared=lab/"prep"
    product = build.stage(prepared, board, args.version, args.public)
    # Share the S3 encrypted ESPHome transport verbatim. Keep board policy separate.
    ha=(build.MUSE/'RadioV01/MuseHA.cpp').read_text(encoding="utf-8")
    link=ha[ha.index('struct Link {'):ha.index('// Event entities')]
    if not link.strip().endswith('};') or 'bool handshake(' not in link:
        raise RuntimeError('Review the upstream ESPHome transport')
    build.write(product/'app/LuxeLink.inc',link.encode())

    def replace(name, before, after):
        path = product / name
        data = path.read_text(encoding="utf-8")
        if data.count(before) != 1:
            raise RuntimeError(f"Unmatched B65 hook in {name}: {before}")
        build.write(path, data.replace(before, after).encode())

    wake = "network_audio_components/muse_wake"
    build.tree(build.MUSE/wake, product/wake)
    tune_echo(product)
    replace("CMakeLists.txt", "foreach(item airplay2", "foreach(item muse_wake airplay2")
    replace("app/CMakeLists.txt", "REQUIRES airplay2", "REQUIRES muse_noise_c muse_wake airplay2")
    replace("platformio.ini", "-DAUDIO_ENABLE_I2S_RX=0",
            "-DAUDIO_ENABLE_I2S_RX=1\n    -DLUXE_VOICE=1")
    replace("lib/ESP32-audioI2S/src/Audio.cpp",
            "#if defined(MNCAST_VOICE) && ENABLE_MUSE_LMS",
            "#if defined(LUXE_VOICE) && ENABLE_MUSE_LMS")
    replace("sdkconfig.defaults", "CONFIG_LOG_DEFAULT_LEVEL_WARN=y", """CONFIG_LOG_DEFAULT_LEVEL_NONE=y
CONFIG_COMPILER_OPTIMIZATION_ASSERTIONS_SILENT=y
CONFIG_COMPILER_OPTIMIZATION_CHECKS_SILENT=y
# CONFIG_ESP_ERR_TO_NAME_LOOKUP is not set""")
    replace(wake+"/wake.cpp", "nullptr,okay_nabu,hey_mycroft,hey_jarvis,stop",
            "nullptr,nullptr,nullptr,hey_jarvis,nullptr")
    replace(wake+"/wake.cpp", "if (!next) return true;",
            "if (!next) return true;\n    if (next != 3) return false;")
    # Classic BT also needs internal RAM when pairing starts after voice.
    # Keep the upstream PSRAM arena and worker stack for that profile.
    replace(wake+"/wake.cpp", "constexpr size_t bytes=40960;", "constexpr size_t bytes=28672;")
    if not args.bluetooth:
        replace(wake+"/wake.cpp", "16,bytes,MALLOC_CAP_SPIRAM|MALLOC_CAP_8BIT",
                "16,bytes,MALLOC_CAP_INTERNAL|MALLOC_CAP_8BIT")
        tune_stack(product)
    replace(wake+"/wake.cpp", "int a=mainModel.infer(features), b=stopModel.infer(features);",
            "int a=mainModel.infer(features), b=stopModel.infer(features);\n        vTaskDelay(1);")
    if args.bluetooth:
        replace("app/CMakeLists.txt", "REQUIRES muse_noise_c", "REQUIRES bt muse_noise_c")
        replace("app/CMakeLists.txt", "set(app_sources main.cpp", "set(app_sources MnBluetooth.cpp main.cpp")
        replace("platformio.ini", "-DMUSE_WROVER=1", "-DMUSE_WROVER=1\n    -DMNCAST_BT=1\n    -DLUXE_BT=1")
        build.write(product/"sdkconfig.defaults", (product/"sdkconfig.defaults").read_bytes()+
                    (HERE.parent/"bluetooth.defaults").read_bytes())
        build.write(product/"app/MnBtProfile.h", b"#pragma once\n#define MN_BT_GUEST 1\n")
    build.tree(prepared/"targets",lab/"targets")
    product=lab/"targets/muse-radio"
    env = os.environ.copy()
    env.pop("SPOTIFY_SECRET", None)
    env["PLATFORMIO_BUILD_DIR"] = str(lab / "build")
    subprocess.run([sys.executable, "-m", "platformio", "run", "--disable-auto-clean",
                    "-e", build.ENV,'-j','8'], cwd=product, env=env, check=True)
    out = lab / "build" / build.ENV
    build.package(out, lab, board, args.version, args.public)
    spare = 0x340000 - (out / "firmware.bin").stat().st_size
    print(f"B{args.version} physical player slot spare bytes:", spare)
    if spare < 0:
        raise SystemExit("Bench image exceeds the OTA slot")


if __name__ == "__main__":
    main()
