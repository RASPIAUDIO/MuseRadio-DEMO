# Signed updates for Muse Luxe, Muse Proto and MnCast

The [Muse Luxe B65](../LUXE.md) and [MnCast B67](../../../README-MnCast.md) players use the signed layout below with different keys. The migration examples and Muse Proto are for ESP-EMU only. This layout uses the first 4 MiB of flash. The fixture uses a private network and disposable keys. No test key belongs in a public release. The [first size study](prototype.md) used a smaller, incompatible Recovery and a different offset.

## What the owner sees

An existing Simple Radio or Squeezelite installation needs a **one-time wired migration**. Neither can install this larger application into its old partition through an ordinary update. The bench builds a new virtual chip from the old settings, leaving the original untouched. There is no physical migration command here.

After migration, connect to Wi-Fi and open the [settings page](../portal/README.md) over Wi-Fi or the serial configurator. Under **Firmware update**, choose **Check GitHub**, then **Review**. Select **Install B…** to approve that exact version or **Cancel** to keep listening. Checking does not download the player. The offer expires after ten minutes. The radio restarts for installation. Reopen settings when playback resumes and check the installed version.

![Confirmation for the simulated B64 to B65 upgrade, with Cancel and Install B65](update-review.png)

*The local page shown in Chrome uses the B64 Muse Luxe emulator's status and a signed test offer. These build numbers belong to the WROVER lab.*

## First conversion

The [converter](../migrate/README.md) recognizes specific legacy layouts and application hashes. It reads settings from the source file, checks their ranges and produces a **new** 16 KiB NVS. A raw NVS copy would not move the separate Squeezelite settings partition or Simple Radio SPIFFS favourites. Never send or commit personal dumps. Keep a verified private original before attempting any future physical migration.

* Simple Radio carries the Wi-Fi network, names, URLs, selected station and volume. The old volume steps are converted to the nearest percentage. Extra stations beyond the 18 factory entries stay visible when the settings fit. The converter refuses over-capacity inputs.
* Squeezelite and SerialConfig carry saved Wi-Fi, LMS player name and server, supported service switches, output selection and ten-band EQ. A matching curve selects a named profile. An individual curve is available under **Imported EQ**. The old numeric loudness value becomes on or off. A setting without an equivalent is kept in the source backup. Review conversion reports before proceeding.
* This cannot import a library or favourites stored on an external LMS server. Reconnecting to the same LMS makes its library available. Unsupported firmware revisions, wrong models and unrecognized user settings stop conversion by default.

**Muse Proto** accepts four legacy fixtures. Simple Radio uses its own two-slot layout and a 15-step volume scale. The converter checks that the original boot selection points to the recognized first slot. Squeezelite and both SerialConfig builds require the Proto recovery image and the exact Proto DAC settings. The older USB applications are identical to the MnCast versions, so a player hash alone cannot identify the model. The [migration guide](../migrate/README.md#recognizing-muse-proto) details the checks.

## Four MiB layout

| Start | Reserved | Purpose |
|---|---:|---|
| 0x000000 | 36 KiB | Boot and ESP-IDF partition table |
| 0x009000 | 16 KiB | Settings and pending update |
| 0x00D000 | 8 KiB | Two OTA selector sectors |
| 0x00F000 | 4 KiB | PHY |
| 0x010000 | 704 KiB | Model-specific Recovery |
| 0x0C0000 | 3,328 KiB | One model-specific player |
| 0x400000 | | End of flash |

Use the [signed image assembler](host/assemble.py) for this geometry. The standalone player build at `0x10000` and PlatformIO's merged image are **not** migration images. The old network prototype and this Recovery are not interchangeable.

## Release channel and trust

The [release host](host/README.md) checks each selected player, its ESP32 image digest, exact version and public key before signing. It has no upload function. The [GitHub URLs](https://docs.github.com/en/repositories/releasing-projects-on-github/linking-to-releases) are independent of the S3 Latest feed. Both tags must stay out of Latest.

| Asset under `https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/download/` | Role |
|---|---|
| `wrover-updates/<board>.ota` | Signed 121-byte offer checked by the player |
| `wrover-b<N>/<board>.bin` | Player for one version and model |

Use `muse-luxe`, `muse-proto` or `mangacast-wrover` for `<board>`. Publish the immutable versioned files first, verify them independently and only then replace the matching channel offers. Keep old versioned files available so an interrupted player can finish. Each new player must carry the same public key as its Recovery. See the [MnCast publishing procedure](../RELEASE.md). The remaining examples use a separate test key.

1. The [player](../portal/Updates.h) checks the board, size, version and P-256 signature. Approval pins the signed offer in NVS and selects Recovery. The browser never supplies a download URL or a verification key.
2. [Recovery](rescue/main/main.c) reads the saved Wi-Fi credentials without overwriting them. It checks the signed offer again, including the board and the last installed version. Both clients use [verified HTTPS](shared/WFetch.h). Only one redirect is allowed, to a GitHub asset host. The fixture uses a different, isolated TLS origin.
3. Recovery stages the full image in PSRAM, checks its length, chip and signed SHA-256, marks the write in NVS, then writes the player in 4 KiB blocks. It reads back the flash and verifies it before changing the [ESP-IDF boot selector](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-reference/system/ota.html).
4. If the download fails before any erase, the previous player boots and shows a retry message. After a write starts, the previous player may no longer be usable. A cold boot returns to Recovery and retries the pinned version, even if the public channel changes. Recovery does not offer a second full player for automatic rollback. A valid but defective firmware can still fail after boot.

The firmware checks signatures for updates. This is separate from hardware secure boot. A wired restore remains necessary if the independent Recovery cannot join Wi-Fi or fetch its pinned file after a partial write.

## Verification report

The original Luxe and MnCast campaign is followed by four Muse Proto migrations with the same signed update protocol.

The [ESP-EMU test](../lab/github_ota.py) started each migrated player, read its live settings, requested a signed offer, approved the exact version, booted Recovery and restarted the resulting B65. The bench compared the application bytes, bootloader, partition table, Recovery and converted settings before and after the update. Each row passed. The values column counts converted NVS entries preserved across OTA, excluding update bookkeeping.

| Model | Legacy image | Approval through | Values | Additional checks |
|---|---|---|---:|---|
| Luxe | Simple Radio | Wi-Fi | 43 | 19 stations, selected stream, volume 36, DAC and amplifier |
| MnCast | Simple Radio | UART | 43 | 19 stations, selected stream, volume 38, OLED |
| Luxe | Squeezelite | Wi-Fi | 5 | LMS name and server, Warm profile |
| MnCast | Squeezelite | Wi-Fi | 6 | LMS name and server, Warm profile, optical output |
| Luxe | SerialConfig | UART | 6 | LMS, imported ten-band EQ |
| MnCast | SerialConfig | UART | 7 | LMS, imported ten-band EQ, optical output |
| MnCast | Earlier SerialConfig | UART | 7 | LMS, imported ten-band EQ, optical output |

All **117 converted values** matched across the Luxe and MnCast runs. The following four Proto migrations added **60 matching values** in a second campaign.

| Model | Legacy image | Approval through | Values | Additional checks |
|---|---|---|---:|---|
| Muse Proto | Simple Radio | Wi-Fi | 43 | 19 presets, selected station, volume, GPIO21 amplifier |
| Muse Proto | Squeezelite | Wi-Fi | 5 | Station, player identity, server, profile |
| Muse Proto | SerialConfig | UART | 6 | Private Improv bridge, Wi-Fi, imported EQ |
| Muse Proto | Earlier SerialConfig | UART | 6 | Private Improv bridge, Wi-Fi, imported EQ |

The Proto Simple Radio run repeated the invalid offer, wrong model, damaged download, power cut at 1 MiB and interrupted retry cases. A separate offline check of the GitHub build left the running player, boot selector and settings unchanged. The Proto's isolated audio regression covered the local player, GPIO0, MP3, AAC, LMS, Sendspin, group access and AirPlay via RAOP.

These are synthetic user settings on recognized legacy program images. The converter validates the old files and builds a new virtual chip. The test does not execute the old firmware or physically repartition a player's flash.

* **Before approval** all three models rejected a corrupt offer, HTTP downgrade, off-host redirect, access denial, short or oversized offer and a correctly signed offer intended for the other model. The installer rejected unapproved versions and repeated requests for the installed version.
* **Before erase** a truncated, altered or oversized player left every old player byte intact. The original B64 could play the 997 Hz local test stream after the failed update.
* **During writing** the bench stopped the emulator after the first 1 MiB and saved its flash. On restart another incomplete download left Recovery selected. When the complete file became available again, Recovery downloaded it from the beginning. Readback matched the signed image, the player booted and the update flags cleared. All three models played the test stream again.
* **Without Internet** all three GitHub-target B64 players reported a clock synchronization error. The local stream, settings, app and boot selection survived. No pending install was created.
* **Live GitHub check** all three GitHub-target players also made a read-only request to their real channel URL. The isolated test supplied DNS and time locally and relayed the TLS byte stream only to GitHub. ESP-IDF verified HTTPS in the guest. All three received the expected HTTP 404 and showed “No release channel for this model yet.” The successful B64 to B65 transfers used the private HTTPS fixture. There was no published WROVER release to install from GitHub.
* **Regression tests** covered MP3, AAC, two LMS interruptions, Multiroom, Sendspin and AirPlay via RAOP, with analogue output on Luxe and S/PDIF on MnCast. The browser test covered both boards over Wi-Fi and the serial bridge. No physical Wi-Fi, sound output or power failure was measured.

### Space in the signed layout

| Build | Model | Player size | Player headroom | Recovery size |
|---|---|---:|---:|---:|
| GitHub B64 | Luxe | 3,360,560 B | 47,312 B | 638,112 B |
| GitHub B64 | MnCast | 3,359,008 B | 48,864 B | 638,128 B |
| Private HTTPS B64 | Luxe | 3,338,816 B | 69,056 B | 618,928 B |
| Private HTTPS B64 | MnCast | 3,337,312 B | 70,560 B | 618,944 B |
| Private HTTPS B65 | Luxe | 3,338,816 B | 69,056 B | Same Recovery |
| Private HTTPS B65 | MnCast | 3,337,328 B | 70,544 B | Same Recovery |
| GitHub B64 | Proto | 3,306,080 B | 101,792 B | 638,112 B |
| Private HTTPS B64 | Proto | 3,284,528 B | 123,344 B | 618,928 B |
| Private HTTPS B65 | Proto | 3,284,400 B | 123,472 B | Same Recovery |

The private build uses a generated test CA and an isolated clock. The GitHub build includes the certificate bundle and SNTP. Check the latter against the slot limits for every candidate.

## Repeat the private test

Start from the `edition` directory. Use the [audio bench prerequisites](../lab/README.md), Python with `cryptography` and an unused work directory outside the source tree. The following PowerShell example uses disposable credentials. Never install the fixture CA on a workstation or a real device.

The version loop builds, signs and verifies all three players by default. Each version folder must contain three `.ota` files and three matching `.bin` files. The `$board` variable selects a single model for Recovery, migration and initial image assembly. Keep the complete signed folders for `--faults`, which also reads a different model's signed offer.

```powershell
$root = 'F:/wgtest'
$catalog = 'D:/codex/ESPRadio/raspiaudio.github.io'
$serial = 'D:/codex/raspiaudio-firmware/dist/web/SerialConfig/firmware'
$board = 'muse-luxe'
$old = 'radio'
$ErrorActionPreference = 'Stop'
New-Item -ItemType Directory -Path $root
function Invoke-WroverPython {
    python -B @args
    if ($LASTEXITCODE) { throw 'WROVER lab command failed' }
}
Invoke-WroverPython -c "from pathlib import Path; from cryptography.hazmat.primitives import serialization as s; from cryptography.hazmat.primitives.asymmetric import ec; import sys; d=Path(sys.argv[1]); k=ec.generate_private_key(ec.SECP256R1()); (d/'test.pem').write_bytes(k.private_bytes(s.Encoding.PEM,s.PrivateFormat.PKCS8,s.NoEncryption())); (d/'test.der').write_bytes(k.public_key().public_bytes(s.Encoding.DER,s.PublicFormat.SubjectPublicKeyInfo))" $root
Invoke-WroverPython wrover/lab/github_server.py --generate "$root/tls"
foreach ($v in 64,65) {
    Invoke-WroverPython wrover/build.py "$root/app" --version $v --public "$root/test.der" --fixture "$root/tls/ca.pem"
    Invoke-WroverPython wrover/ota/host/release.py prepare --images "$root/app/emulation" --key "$root/test.pem" --public "$root/test.der" --out "$root/b$v"
    Invoke-WroverPython wrover/ota/host/release.py verify --assets "$root/b$v" --public "$root/test.der" --version $v
}
Invoke-WroverPython wrover/ota/configure.py "$root/r" --board $board --public "$root/test.der" --fixture "$root/tls/ca.pem"
$case = "$root/$board-$old"
New-Item -ItemType Directory -Path $case
Invoke-WroverPython wrover/migrate/fixture.py --catalog $catalog --serial $serial --board $board --firmware $old --output "$case/legacy.bin" --expect "$case/expected.json"
Invoke-WroverPython wrover/migrate/migrate.py --board $board --source "$case/legacy.bin" --output "$case/nvs.bin"
Invoke-WroverPython wrover/ota/host/assemble.py --assets "$root/b64" --public "$root/test.der" --recovery "$root/r/artifacts/fixture/$board" --board $board --version 64 --nvs "$case/nvs.bin" --out "$case/initial.bin"
```

In WSL, from the same checkout, use the lab Python environment. Each run requires a fresh output directory.

```bash
root=/mnt/f/wgtest
case_dir="$root/muse-luxe-radio"
unshare -Urn "$HOME/muse-test33/bin/python" -Bu wrover/lab/github_ota.py \
    --tls "$root/tls" --assets "$root/b65" --image "$case_dir/initial.bin" \
    --expect "$case_dir/expected.json" --output "$HOME/mw-luxe-radio-run1" --faults
```

For other cases, reuse the signed folders. Set `$board` and `$old`, repeat from the Recovery command and update the Linux paths. Reuse an existing Recovery build only for the same board, source, public key and HTTPS configuration.

| `$board` | Supported `$old` values |
|---|---|
| `muse-luxe` | `radio`, `squeezelite`, `serial` |
| `muse-proto` | `radio`, `squeezelite`, `serial`, `serial-old` |
| `mangacast-wrover` | `radio`, `squeezelite`, `serial`, `serial-old` |

For example, use `$board = 'muse-proto'` and `$old = 'serial'` for the Proto USB fixture. Point the Linux command at `case_dir="$root/muse-proto-serial"` and give it a fresh output directory. Add `--serial` to `github_ota.py` to approve through the emulated UART. The source firmware choice and approval transport are independent. Omit `--faults` for the short test. Use `--offline` instead for a [GitHub-target image](host/README.md) assembled without the test CA. The isolated offline test does not contact GitHub.

The test writes synthetic status snapshots, plain logs and a private copy of the virtual flash. Logs must end in `migration and signed HTTPS update` for a successful upgrade. Recheck the channel on every release candidate. Positive tests with a published GitHub asset and hardware validation remain separate steps.
