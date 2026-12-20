"""Make a local Muse-only update kit from a verified build and the published r35 app."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import tempfile
import zipfile

ROOT = Path(__file__).resolve().parents[1]
BETA = "muse-radio-s3-squeezelite"
STABLE = "muse-radio-s3"
LAYOUT = "6ed3f374362892d679d9fb124348e0713a77996a612ca14b17c61bb902129446"
R35 = "f75c6dabf51e8e1394e7e079ffc364edc5b7223895f8bd550182f5a4ee8a67f0"


def read(path):
    return json.loads(path.read_text(encoding="utf-8"))


def dump(path, obj):
    path.write_text(json.dumps(obj, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")


def package(stable):
    catalog = ROOT / "dist/web/SerialConfig"
    profiles = {p["id"]: p for p in read(catalog / "boards.json")}
    with tempfile.TemporaryDirectory() as temp:
        dest = Path(temp)
        shutil.copytree(ROOT / "web", dest / "web", ignore=shutil.ignore_patterns("firmware"))
        client = dest / "web/SerialConfig"
        # The workspace README describes additional targets outside this two-image kit.
        (client / "README.md").unlink(missing_ok=True)
        profiles[STABLE]["title"] = "Muse Radio S3 - Restore official r35"
        dump(client / "boards.json", [profiles[BETA], profiles[STABLE]])
        for key in [BETA, STABLE]:
            p = catalog / "firmware" / key
            target = client / "firmware" / key
            target.mkdir(parents=True)
            upgrade = read(p / "upgrade.json")
            manifest = read(p / "manifest.json")
            [device] = manifest["builds"]
            [part] = device["parts"]
            if (part["offset"] != 0x400000 or device["chipFamily"] != "ESP32-S3"
                    or not manifest["keep_user_data"] or manifest["new_install_prompt_erase"]
                    or upgrade["partition_table_sha256"] != LAYOUT or upgrade["board"] != key):
                raise ValueError(f"Unexpected update layout for {key}")
            data = (stable if key == STABLE else p / part["path"]).read_bytes()
            digest = hashlib.sha256(data).hexdigest()
            if (digest != (R35 if key == STABLE else upgrade["sha256"])
                    or manifest["version"].encode() not in data or len(data) > 0x400000):
                raise ValueError(f"Invalid application for {key}")
            if key == BETA:
                edition = manifest["version"].split("-")[-1]
            part["path"] = f"application-{digest[:16]}.bin"
            upgrade.update(sha256=digest, bytes=len(data), remaining_bytes=0x400000-len(data))
            (target / part["path"]).write_bytes(data)
            dump(target / "manifest.json", manifest)
            dump(target / "upgrade.json", upgrade)
        for doc in ["MUSE-SQUEEZELITE.md", "MUSE-RESULTS.md"]:
            shutil.copyfile(ROOT / doc, dest / doc)
        shutil.copytree(ROOT / "docs/muse-edition", dest / "docs/muse-edition")
        (dest / "START.txt").write_text("""Muse Radio S3 with the r35 layout only. Back up your device before updating.
From this folder run
  python -m http.server 8767 --bind 127.0.0.1 --directory web
Open http://127.0.0.1:8767/SerialConfig/ in Chrome.
Choose Muse Radio unified firmware or Restore official r35. Both write app0 only.
Connect the Muse in BOOT mode, then choose Update firmware.
For configuration after normal startup, use Open settings over USB.
See MUSE-SQUEEZELITE.md and MUSE-RESULTS.md for details and limits.
""", encoding="utf-8")
        files = sorted(f for f in dest.rglob("*") if f.is_file())
        sums = dest / "SHA256SUMS"
        sums.write_text("".join(hashlib.sha256(f.read_bytes()).hexdigest() + "  " +
                                f.relative_to(dest).as_posix() + "\n" for f in files), encoding="utf-8")
        archive = ROOT / "dist" / f"Muse-Radio-Squeezelite-{edition}.zip"
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as z:
            for f in [sums, *files]:
                z.write(f, f.relative_to(dest))
        print(archive)


if __name__ == "__main__":
    cli = argparse.ArgumentParser(description=__doc__)
    cli.add_argument("r35", type=Path, help="Original published r35 firmware.bin")
    package(cli.parse_args().r35)
