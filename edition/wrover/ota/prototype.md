# Archived size experiment for the 4 MiB boards

This earlier, raw TCP test predates signed releases. Use the [current GitHub OTA bench](README.md) for all new work. The sizes, setup and risk assessment below apply to the earlier prototype only.

**Use only with ESP-EMU.** Neither virtual layout is a migration image. The regular WROVER build still uses its single factory player. The test here creates a separate, disposable flash device. It runs the small Recovery firmware, then a complete Muse Luxe or MnCast player. It never uses the production webloader, a public update feed or a physical serial port.

## Why one player and a rescue application

The [normal ESP-IDF OTA scheme](https://docs.espressif.com/projects/esp-idf/en/latest/esp32/api-reference/system/ota.html) needs two partitions capable of holding the player. After leaving the first 64 KiB for the bootloader, partition table and settings, two equal slots can each use at most 2,064,384 bytes before alignment. Each player already exceeds 3.3 MB. Compressing the file in transit would not make two executable copies fit.

This experiment uses the [factory boot path](https://docs.espressif.com/projects/esp-idf/en/stable/esp32/api-guides/partition-tables.html) and **one** `ota_0` player. The simulator starts with an empty OTA selector. The bootloader chooses Recovery. A valid OTA selector starts the player. [Partition table](recovery/lab.csv)

| Offset | Size | Contents |
|---|---:|---|
| 0x000000 | 36 KiB | Boot area and partition table |
| 0x009000 | 16 KiB | Settings and fixture metadata |
| 0x00D000 | 8 KiB | Redundant OTA selection sectors |
| 0x00F000 | 4 KiB | PHY |
| 0x010000 | 640 KiB | Fixed Recovery |
| 0x0B0000 | 3,392 KiB | One model-specific player |
| 0x400000 | | End of flash |

### How the bench works

1. The host checks a fresh B64 manifest and pins the exact model, byte count and SHA-256 in the disposable NVS. A different earlier player can occupy the target slot. This starts **after** the boot selector has switched to Recovery.
2. Recovery joins the isolated test network as a station. The bench serves the application bytes over local TCP. Recovery stages the whole file in the 4 MiB PSRAM before any flash erase. It compares the size, chip and digest with the preloaded plan. The file server cannot choose a new digest.
3. Recovery writes only the player partition using ESP-IDF's OTA API. The OTA selector still points to Recovery. The code checks the ESP image and hashes a fresh flash read before selecting the player.
4. The harness power cycles the same virtual chip, observes the board's output and checks the original settings. The serial-only lab action exercises the reverse transition to Recovery with the same partition layout. The default single-player layout cannot perform this action.

A download interrupted before verification leaves the previous player bytes intact. An interruption **during** the write can destroy the previous player. Recovery remains available to retry the transfer. There is no second player for automatic rollback. A valid but defective application can also fail after boot.

## Measured results on the 4 MiB emulator

| Binary | Bytes | Partition capacity | Headroom |
|---|---:|---:|---:|
| Recovery with Wi-Fi and PSRAM staging | 548,848 | 655,360 | 106,512 |
| Muse Luxe player | 3,351,328 | 3,473,408 | 122,080 |
| MnCast player with selectable optical output | 3,349,680 | 3,473,408 | 123,728 |

Both runs started with the previous WROVER lab image in the player partition. The simulated Wi-Fi server sent an oversized length, a truncated transfer and a same-length file with one corrupted byte. Recovery rejected all three before erasing the old player. A fourth run stopped ESP-EMU after the first MiB had been written. The next boot loaded the same Recovery and downloaded the entire file again. The flash bytes matched the build, NVS remained byte-identical through installation and the new player loaded the test station with volume 42 and profile 2. A LAN request to select Recovery was denied. The serial fixture successfully selected it for another boot.

The MnCast also passed with optical selected in NVS. On the first boot after installation the GPIO4 receiver decoded separate 997 Hz and 1511 Hz test tones. The analogue MnCast and Luxe runs decoded a 997 Hz tone on both I²S channels.

**Recommendation.** The first experiment reserved 704 KiB for Recovery, leaving 56,544 bytes on Luxe and 58,192 on MnCast. A 640 KiB reservation recovers another 65,536 bytes for each player. The [build-only size probe](probe/README.md) measures 530,192 bytes without the PSRAM staging workflow. Size the real updater with signature verification and network dependencies before freezing the production layout.

## Reproduce

From `edition`, build both players using the [WROVER instructions](../README.md). Copy the Recovery project into a fresh short directory, for example on Windows.

```powershell
Copy-Item -Recurse wrover/ota/recovery F:/wrOT1
Push-Location F:/wrOT1
python -m platformio run -e recovery_lab
Pop-Location
```

The test uses the individual bootloader, partition table and application binaries. Do **not** use PlatformIO's merged `firmware.factory.bin`. It can place Recovery at the player offset.

Use the [same Linux or WSL setup](../lab/README.md) as the audio bench.

```bash
PY="$HOME/muse-test33/bin/python"
BUILD=/mnt/f/w64o/emulation
REC=/mnt/f/wrOT1/.pio/build/recovery_lab
OUT="$(mktemp -d)"
for b in muse-luxe mangacast-wrover; do
    unshare -Urn "$PY" -Bu wrover/lab/ota.py --recovery "$REC" \
      --board "$b" --image "$BUILD/$b/virtual-4M.bin" --output "$OUT/$b"
done
```

To test replacement instead of an empty player, add `--previous /path/to/previous/virtual-4M.bin`. It must have a different hash, the same board ID and a matching lab manifest. Add `--optical` for the extra MnCast run. The test refuses non-empty source settings. Captures contain generated test tones.

## What a release would still need

* Inspect actual flash size, PSRAM, pin revision, bootloader and partition table on each board. Some older WROVER images start the player at `0x150000`, with only 2,752,512 bytes available. An older image cannot accept the new player as a normal OTA. A first wired migration needs an explicit backup, a board-specific conversion of settings, and a tested way back.
* Have the running player check a model-specific, authenticated release manifest and obtain user approval. Store a verified update plan separately from the Wi-Fi settings. Recovery needs an independent way to trust the image, reject incompatible boards and prevent unwanted downgrades. The lab pins a single approved digest out of band. It does not implement release signing, a GitHub client or TLS.
* Provide a physical route to Recovery and Wi-Fi setup even if a new player crashes or saved credentials no longer work. Recovery in this experiment uses disposable test credentials and a fixed isolated endpoint. It waits for the harness to restart it. Add timeout, retry, progress and accessible failure feedback for both the screenless Luxe and the MnCast OLED.
* Retain a rescue image independent of the player. Test actual power cuts, RF losses, download retries, flash wear, memory and analogue output on both board revisions. Add a release size gate against the **smaller OTA slot**, leaving growth room for both binaries.
