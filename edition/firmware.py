#!/usr/bin/env python3
"""Build Raspiaudio boards, then check and assemble local Web Serial updates."""

import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
from dataclasses import dataclass
from functools import partial
from http.server import SimpleHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path


ROOT = Path(__file__).resolve().parent
BUILD = ROOT / "build"
DIST = ROOT / "dist"
WEB = DIST / "web"
CATALOG = json.loads((ROOT / "boards.json").read_text(encoding="utf-8"))
SECTOR = 4096


@dataclass(frozen=True)
class Partition:
    name: str
    kind: int
    subtype: int
    offset: int
    size: int


def load_json(path):
    return json.loads(path.read_text(encoding="utf-8"))


def write_json(path, value):
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.NamedTemporaryFile(mode="w", encoding="utf-8", dir=path.parent, delete=False) as handle:
        json.dump(value, handle, indent=2, ensure_ascii=False)
        handle.write("\n")
        temporary = Path(handle.name)
    temporary.replace(path)


def configurations():
    return {
        name: {**CATALOG["families"][entry["family"]], **entry}
        for name, entry in CATALOG["boards"].items()
    }


def partition_table(raw, capacity):
    result = {}
    for offset in range(0, len(raw) - 31, 32):
        record = raw[offset:offset + 32]
        magic, kind, subtype, start, size, label, _ = struct.unpack("<HBBII16sI", record)
        if magic == 0xEBEB:
            if hashlib.md5(raw[:offset]).digest() != record[16:]:
                raise ValueError("Invalid partition table checksum")
            break
        if record == b"\xff" * 32:
            break
        if magic != 0x50AA or not size:
            raise ValueError("Invalid ESP-IDF partition entry")
        name = label.split(b"\0", 1)[0].decode("ascii")
        if not name or name in result or start % SECTOR or start + size > capacity:
            raise ValueError(f"Invalid partition geometry for {name}")
        result[name] = Partition(name, kind, subtype, start, size)
    if not result:
        raise ValueError("Empty partition table")
    end = 0
    for partition in sorted(result.values(), key=lambda item: item.offset):
        if partition.offset < end:
            raise ValueError(f"Overlapping partition {partition.name}")
        end = partition.offset + partition.size
    return result


def decode_app(data, chip_id):
    if (len(data) < 80 or data[0] != 0xE9 or int.from_bytes(data[12:14], "little") != chip_id
            or data[32:36] != b"2T\xcd\xab"):
        raise ValueError("The application image does not match the selected ESP32 target")
    version = data[48:80].split(b"\0", 1)[0].decode("ascii")
    if not version:
        raise ValueError("The application image does not contain a firmware version")
    return version


def digest(data):
    return hashlib.sha256(data).hexdigest()


def build_key(board):
    # Proto and MangaCast use one binary and retain different settings in NVS.
    return board["family"] + "-" + board["build_profile"]


def run_logged(command, destination, cwd, env=None):
    print(f"  Build log {destination}", flush=True)
    with destination.open("w", encoding="utf-8") as log:
        process = subprocess.run(command, cwd=cwd, env=env, stdout=log, stderr=subprocess.STDOUT)
    if process.returncode:
        raise RuntimeError(f"Compilation failed with exit code {process.returncode}. See {destination}")


def build(board, toolchains):
    source = ROOT / "targets" / board["source"]
    output = BUILD / build_key(board)
    output.mkdir(parents=True, exist_ok=True)
    if "overlay" in board:
        shutil.copyfile(ROOT / "profiles" / board["overlay"], output / "sdkconfig.board")
    backend = board["toolchain"]
    config = toolchains[backend]
    env = os.environ.copy()
    env.pop("SPOTIFY_SECRET", None)
    if backend == "platformio":
        env["PLATFORMIO_BUILD_DIR"] = str(output)
        command = [config.get("python") or sys.executable, "-m", "platformio", "run",
                   "--disable-auto-clean", "-e", board["build_profile"]]
        output = output / board["build_profile"]
    elif backend == "s31":
        command = ["pwsh", "-NoProfile", "-File", str(ROOT / "tools/build-s31.ps1"),
                   "-Source", str(source), "-Output", str(output), "-Idf", config["idf"],
                   "-Tools", config["tools"], "-Python", config["python"]]
    elif backend == "legacy":
        prefix = []
        if os.name == "nt":
            prefix = ["wsl.exe", "-d", config["wsl_distribution"], "--exec"]

        def linux(path):
            return subprocess.check_output(
                [*prefix, "wslpath", "-a", path.as_posix()], text=True).strip() if prefix else str(path)

        command = [*prefix, "bash", linux(ROOT / "tools/build-legacy.sh"), linux(source), linux(output),
                   board["target"], board["build_profile"], str(board["audio_depth"]),
                   config["idf"], config["python"], *config["tools"]]
    else:
        raise ValueError(f"Unknown build backend {backend}")
    env.pop("IDF_PATH", None)
    run_logged(command, BUILD / f"{build_key(board)}.log", source, env)
    return output


def application_data(board, output):
    data = (output / board["application"]).read_bytes()
    raw_table = (output / board["partition_binary"]).read_bytes()
    partitions = partition_table(raw_table, board["flash_size"])
    app = partitions[board["application_slot"]]
    flash_files = load_json(output / "flasher_args.json")["flash_files"]
    if (app.kind != 0 or app.offset not in {int(address, 0) for address in flash_files}
            or len(data) > app.size or (len(data) + SECTOR - 1) // SECTOR * SECTOR > app.size):
        raise ValueError("The application does not fit the slot described by the SDK")
    for label, (offset, size) in board.get("layout", {}).items():
        slot = partitions[label]
        if slot.offset != offset or slot.size != size:
            raise ValueError(f"Unexpected installed layout for partition {label}")
    version = decode_app(data, board["chip_id"])
    if b"IMPROV" not in data or board["serial_profile"].encode() not in data:
        raise ValueError("The application does not expose the expected USB capability")
    return data, raw_table, partitions, app, board.get("ui_version", version)


def package(name, board, output):
    data, raw_table, partitions, app, version = application_data(board, output)
    destination = WEB / "SerialConfig" / "firmware" / name
    destination.mkdir(parents=True, exist_ok=True)
    checksum = digest(data)
    filename = f"application-{checksum[:16]}.bin"
    (destination / filename).write_bytes(data)
    manifest = {
        "name": board["label"], "version": version,
        "keep_user_data": True, "new_install_prompt_erase": False,
        "new_install_improv_wait_time": board["improv_wait_seconds"],
        "builds": [{"chipFamily": board["chip_family"], "parts": [{"path": filename, "offset": app.offset}]}],
    }
    write_json(destination / "upgrade.json", {
        "board": name, "chip": board["target"], "application": app.name,
        "partition_table_sha256": digest(raw_table),
        "layout": {part.name: [part.offset, part.size, part.kind] for part in partitions.values()},
        "sha256": checksum, "bytes": len(data), "remaining_bytes": app.size - len(data),
        "hardware": board.get("hardware", {}), "settings": board.get("settings", {}),
    })
    write_json(destination / "manifest.json", manifest)
    print(f"  {name}, version {version}, {len(data):,} bytes at {app.offset:#x}, {app.size-len(data):,} free", flush=True)


def verify(name, board):
    folder = WEB / "SerialConfig" / "firmware" / name
    manifest, receipt = load_json(folder / "manifest.json"), load_json(folder / "upgrade.json")
    [part] = manifest["builds"][0]["parts"]
    data = (folder / part["path"]).read_bytes()
    layout = receipt["layout"]
    start, size, kind = layout[board["application_slot"]]
    sector_end = start + (len(data) + SECTOR - 1) // SECTOR * SECTOR
    listed_layout = {label: [offset, size] for label, (offset, size, _) in layout.items()}
    if (not manifest["keep_user_data"] or manifest["new_install_prompt_erase"] or kind != 0
            or manifest["builds"][0]["chipFamily"] != board["chip_family"]
            or part["offset"] != start or sector_end > start + size or digest(data) != receipt["sha256"]
            or listed_layout != board["layout"]):
        raise ValueError(f"Unexpected update package for {name}")
    decode_app(data, board["chip_id"])
    # Model esptool's sector erase before checking every non-app partition.
    seed = bytes((0x69, 0xA7, 0x13, 0xF5)) * (board["flash_size"] // 4)
    image = bytearray(seed)
    image[start:sector_end] = data.ljust(sector_end - start, b"\xff")
    for label, (offset, length, _) in layout.items():
        if label != board["application_slot"] and image[offset:offset + length] != seed[offset:offset + length]:
            raise ValueError(f"The update can touch the {label} partition")
    print(f"  {name}, chip ID, SHA-256, app slot and sector boundaries verified")


def stage_web(boards):
    shutil.copytree(ROOT / "web", WEB, dirs_exist_ok=True)
    listing = []
    for name, board in boards.items():
        folder = WEB / "SerialConfig" / "firmware" / name
        update = f"./firmware/{name}/manifest.json" if (folder / "manifest.json").is_file() else None
        listing.append({"id": name, "title": board["label"], "serialProfile": board["serial_profile"],
                        "manifest": update, "page": board["serial_page"], "releasedLayout": board["released_layout"]})
    write_json(WEB / "SerialConfig" / "boards.json", listing)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    commands = parser.add_subparsers(dest="command", required=True)
    commands.add_parser("list")
    board_choices = ["all", *configurations()]
    compile_parser = commands.add_parser("build")
    compile_parser.add_argument("board", choices=board_choices)
    compile_parser.add_argument("--toolchains", type=Path, default=ROOT / "toolchains.local.json")
    commands.add_parser("lab-s3").add_argument("--toolchains", type=Path, default=ROOT / "toolchains.local.json")
    classic = commands.add_parser("lab-wrover", help="Build B64 virtual ESP32 images without staging the webloader")
    classic.add_argument("directory", type=Path, help="Short, separate build directory")
    classic.add_argument("--board", choices=["muse-luxe", "mangacast-wrover", "muse-proto"])
    classic.add_argument("--public", type=Path, help="Lab signing public key, DER SPKI")
    classic.add_argument("--fixture", type=Path, help="Private ESP-EMU HTTPS CA")
    classic.add_argument("--version", type=int, default=64)
    commands.add_parser("verify").add_argument("board", choices=board_choices)
    commands.add_parser("serve").add_argument("--port", type=int, default=8767)
    ui = commands.add_parser("menu", help="Run the native Muse menu preview on Linux / WSL")
    entry = ui.add_mutually_exclusive_group()
    entry.add_argument("--settings", action="store_true", help="Start in Settings")
    entry.add_argument("--guide", action="store_true", help="Start in the interactive button guide")
    ui.add_argument("--scale", type=int, choices=[1,2,3], default=2)
    sim = commands.add_parser("simulate",help="Run the B35 Muse front panel on Linux / WSL")
    sim.add_argument("--lab",type=Path,required=True,help="esp-emu 1.4 lab")
    sim.add_argument("--build",type=Path,required=True,help="Folder with firmware.bin and partitions.bin")
    sim.add_argument("--seed",type=Path,required=True,help="Synthetic Lab FM LittleFS")
    sim.add_argument("--web",type=Path,required=True,help="SerialConfig/firmware/s3 folder")
    sim.add_argument("--output",type=Path,required=True,help="New output directory")
    sim.add_argument("--smoke",action="store_true",help="Exercise GPIO and capture LCD frames without a window")
    sim.add_argument("--settings", action="store_true", help="Open Settings after the panel boots")
    sim.add_argument("--lms",help="Optional real server HOST:9000 for interactive use")
    args = parser.parse_args()
    if args.command == "lab-wrover":
        folder = "wrover"
        cmd = [sys.executable, "-B", str(ROOT / folder / "build.py"), str(args.directory)]
        for flag in ("board", "checkout", "toolchains", "version", "public", "fixture"):
            value = getattr(args, flag, None)
            if value is not None:
                cmd.extend(["--" + flag, str(value)])
        return subprocess.call(cmd)
    if args.command=="menu":
        cmd=[sys.executable,str(ROOT/"tools/emulator/fast_panel.py"),"--scale",str(args.scale)]
        if args.settings: cmd.append("--settings")
        if args.guide: cmd.append("--guide")
        return subprocess.call(cmd)
    if args.command=="simulate":
        if args.lms and args.smoke: parser.error("Use virtual LMS during automated tests")
        if args.settings and args.smoke: parser.error("--settings requires the interactive panel")
        from tools.emulator.workflow import simulate
        return simulate(args)
    boards = configurations()
    if args.command == "list":
        for name, board in boards.items():
            print(f"{name:20} {board['target']:10} {board['build_profile']}")
        return 0
    if args.command == "serve":
        stage_web(boards)
        server = ThreadingHTTPServer(("127.0.0.1", args.port),
                                     partial(SimpleHTTPRequestHandler, directory=WEB))
        with server:
            print(f"USB Configurator at http://127.0.0.1:{args.port}/SerialConfig/", flush=True)
            try:
                server.serve_forever()
            except KeyboardInterrupt:
                pass
        return 0
    if args.command == "lab-s3":
        lab = {**CATALOG["families"]["wrover"], "family": "lab",
               "target": "esp32s3", "chip_id": 9, "flash_size": 8388608,
               "serial_profile": "muse-radio-squeezelite", "build_profile": "S3-i2s",
               "audio_depth": 16, "overlay": "muse-radio-squeezelite.sdkconfig",
               "partition_csv": "partitions-s3-lab.csv", "layout": {"ota_0": [0x190000, 0x650000]}}
        output = build(lab, load_json(args.toolchains))
        data, _, _, app, version = application_data(lab, output)
        print(f"Muse Radio Squeezelite lab {version}, {len(data):,} bytes at {app.offset:#x}")
        return 0

    selected = boards if args.board == "all" else {args.board: boards[args.board]}
    if args.command == "verify":
        for name, board in selected.items():
            verify(name, board)
        return 0
    toolchains = load_json(args.toolchains)
    built = {}
    failures = []
    for name, board in selected.items():
        print(f"Building {name}", flush=True)
        key = build_key(board)
        try:
            if key not in built:
                built[key] = build(board, toolchains)
            package(name, board, built[key])
            verify(name, board)
        except (OSError, ValueError, RuntimeError, subprocess.SubprocessError) as error:
            failures.append((name, error))
    stage_web(boards)
    for name, error in failures:
        print(f"{name} failed: {error}", file=sys.stderr)
    return 1 if failures else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (OSError, ValueError, KeyError, RuntimeError) as error:
        print(error, file=sys.stderr)
        sys.exit(1)
