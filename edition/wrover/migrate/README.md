# Bringing WROVER settings into the B64 emulator

This is an offline settings converter for Muse Luxe, Muse Proto and the original MnCast. It runs on synthetic data in the [WROVER lab](../README.md). Nothing in this directory connects to a player or writes to a device.

**Never send a personal flash backup or put one in the repository or in build artifacts.** A flash image can contain Wi-Fi passwords, private stream URLs and account data. Treat any converted NVS partition as private too. Use only generated test data for the procedure below. Keep the original unchanged. Unmapped fields remain recoverable only from that original.

## Reproduce the migration

Use Python 3.11 or newer. The converter needs only the standard library. The fixture builder also needs the local public loader checkout and Espressif’s `components/spiffs/spiffsgen.py` for Simple Radio. It searches `IDF_PATH`, the default PlatformIO package location and the WROVER lab ESP-IDF tree. Supply `--spiffsgen PATH` if needed.

Run from this directory. Choose an empty private work directory outside the checkout. The commands below use the local release catalog and never fetch anything.

```powershell
$catalog = "D:/codex/ESPRadio/raspiaudio.github.io"
$board = "muse-luxe"
$work = New-Item -ItemType Directory -Path (Join-Path $env:TEMP ([guid]::NewGuid().ToString()))

python -B fixture.py --catalog $catalog --board $board --firmware radio --output "$work/legacy.bin" --expect "$work/expected.json"
python -B migrate.py --board $board --source "$work/legacy.bin" --output "$work/migrated-nvs.bin"
```

Repeat in a new directory with `mangacast-wrover` for MnCast or `muse-proto` for Muse Proto. Choose `--firmware squeezelite` for the older LMS player. The optional `serial` and `serial-old` cases require `--serial PATH/TO/SerialConfig/firmware`. Only MnCast and Proto have a pinned `serial-old` image. Both USB variants use the legacy Squeezelite partition layout.

* `legacy.bin` contains 4 MiB of **synthetic** flash. The fixture reads only the bootloader, partition table and known application ranges of the local release files. All old settings, OTA state and filesystem contents are excluded. It generates test Wi-Fi and playback settings separately.
* `expected.json` contains the synthetic values to check against the guest API. It is generated independently of the converter. The benchmark uses an isolated network with a local test server. Keep internet access disabled.
* `migrated-nvs.bin` contains exactly 16 KiB for the virtual partition at `0x9000`. It is only one part of a disposable emulator image. It cannot change a physical partition layout or serve as an OTA update.
* The command prints a redacted report including the original SHA-256. It creates a new file without overwriting existing paths. The destination filesystem must support hard links. Re-running with the same destination deliberately fails.

## Accepted sources

[legacy.py](legacy.py) pins each complete 4 KiB partition-table sector and every accepted player and recovery application by length and SHA-256. The selected board must match both layout and code.

| Legacy source | Settings | Program and filesystem |
| --- | --- | --- |
| Simple Radio 1.0, Luxe and MnCast | NVS at `0x9000`, 20 KiB | `app0` at `0x10000`, 3 MiB. SPIFFS at `0x310000`, 960 KiB |
| Simple Radio 1.0, Proto | NVS at `0x9000`, 20 KiB | Two 1280 KiB slots at `0x10000` and `0x150000`. SPIFFS at `0x290000`, 1472 KiB |
| Squeezelite and legacy SerialConfig updates | NVS at `0x9000`, 16 KiB. `settings` at `0x3f0000`, 64 KiB | Recovery at `0x10000`. Player at `0x150000`, capacity `0x2a0000` |
| WROVER emulator destination | New NVS at `0x9000`, 16 KiB | The [player](../wrover-lab.csv) and [Recovery experiment](../ota/README.md) use their own layouts |

The loader catalog contains `Radio` and `Squeezelite` folders under each of `Luxe`, `Mncast` and `Proto`. The MnCast radio catalog divides one image into eight 512 KiB parts. The serial updates come from the project’s earlier `SerialConfig/firmware` directory. Only the pinned applications are recognized. These checks identify known code and layout. They cannot certify the authenticity or health of a complete backup.

### Recognizing Muse Proto

* **Simple Radio** has a second slot that may contain stale code. The converter requires the exact published selection records at `0xe000` through `0xffff` pointing to `app0`. The test builder reconstructs those records and leaves `app1` erased. An unknown boot selection fails even if the first slot matches.
* **Squeezelite** uses the Proto recovery and the pinned `I2S-4MFlash.16.2.1254.master-v4` player or one of its two known USB replacements. The Proto and MnCast USB applications are byte-for-byte identical. The converter checks the recovery image and the [board profile](../../boards.json) independently. Proto requires `model=I2S,bck=5,ws=25,do=26,mute=21:0`. Any populated target, rotary, display, S/PDIF, I²C or GPIO assignment makes the profile ambiguous. MnCast requires its own DAC, rotary and display settings. These checks cannot identify the physical PCB.
* Other applications, including Bluetooth, TWS and Home Assistant, have no verified settings migration here. The `--allow-backup-only` switch cannot override a board or firmware mismatch.

## What carries over

### Simple Radio

The [Luxe](https://github.com/RASPIAUDIO/Muse_Luxe_radio/blob/main/museLuxe_radio/museLuxe_radio.ino), [Proto](https://github.com/RASPIAUDIO/museProto_radio/blob/main/museProto_radio/museProto_radio.ino) and [MnCast](https://github.com/RASPIAUDIO/MangaRadio/blob/main/MangaRadio/MangaRadio.ino) sketches store station names and URLs in the SPIFFS files `/nameS` and `/linkS`. Two ASCII digits in each of `/station` and `/volume` hold the zero-based selection and the last volume.

* **The 19th favourite remains visible.** Test lists include 19 entries. The converter preserves every pair in its original order, including a selection of station 19. It sets `mw64/count` above the 18 default rows. Shorter lists keep their positions and B64 fills the remaining rows from its defaults. The firmware supports up to 100 rows, subject to available NVS space. The conversion fails if it cannot retain all rows.
* Names and HTTP(S) links must fit the portal’s 48-byte and 256-byte limits. The converter removes surrounding ASCII spaces from URLs, reports the count and preserves the query string. It never requests a stream.
* The volume becomes the nearest percentage of 33 steps on Luxe, 15 on Proto or 21 on MnCast. Zero remains zero. This preserves a relative dial position. Actual sound levels depend on the amplifier and gain curve.
* Luxe and Proto use the `muse` IotWebConf prefix and a 281-byte `eeprom/eeprom` blob. The two 33-byte station Wi-Fi fields start at byte offsets 70 and 103, following the [header](https://github.com/RASPIAUDIO/museProto_radio/blob/main/muse_lib/src/IotWebConf.h) and [field order](https://github.com/RASPIAUDIO/museProto_radio/blob/main/muse_lib/src/IotWebConf.cpp) in the Proto library. The setup access-point secret stays behind.
* MnCast uses null-terminated `/ssid` and `/pwd` in SPIFFS. The new [portal](../portal/Portal.cpp) reads the active network from `mw64/ssid` and `mw64/pass`.

The test fixtures select the local Lab stream. The expected displayed volumes are 36 for Muse Luxe, 40 for Muse Proto and 38 for MnCast. A second preset checks UTF-8 handling.

### Legacy Squeezelite

The earlier `targets/squeezelite-legacy` sources define the active Wi-Fi blobs in `components/wifi-manager/network_wifi.c` and the separate `settings/config` namespace in `components/platform_config/nvs_utilities.c`. The converter reads the active pair only. It never executes a stored command.

* The `autoexec` flag, player name from `-n` and LMS host from `-s` become the [129-byte LMS configuration](../../targets/muse-radio/network_audio_components/muse_lms/muse_lms.h) in `muse_audio/lms1`. The old AirPlay enable flag maps to `muse_audio/airplay2`.
* The `-o` argument selects analog I2S or the original MnCast optical output. Only a verified MnCast SPDIF profile can enable `mw64/optical`. Legacy GPIO assignments are never copied. In particular GPIO33 stays an input on MnCast.
* Matching ten-band settings select Flat, Balanced, Warm or Speech. Other supported curves use profile 4 and `mw64/eqlegacy` with ten signed gains between −12 and +12 dB, an enable byte and a loudness byte. Positive legacy loudness becomes on. The report flags this normalization. Keep the original for the exact old strength.
* These releases do not store the Simple Radio preset list or a comparable local volume. The emulator inherits B64 factory stations and volume 30. The demo sets the LMS name to **Lab legacy**, checks Warm on the release apps and uses a custom EQ on the serial builds. It enables optical output on MnCast.

## Rejection and limits

The converter rejects unknown boards and app hashes, incomplete or encrypted NVS, conflicting entries, invalid item CRCs, malformed credentials, unsupported commands, invalid controls and mismatched or oversized station lists. A clean SPIFFS directory must have valid block magic, headers and page references. SPIFFS has no data checksum. Structural validation cannot detect every possible changed byte.

Unrecognized extra SPIFFS files, saved editor fields, secondary networks, non-default decoder options and extra Squeezelite settings require explicit `--allow-backup-only`. This acknowledges that those fields remain solely in the original. It never bypasses layout, board, integrity, URL, capacity or control checks. Driver state, old access-point settings, pin maps, arbitrary unrelated NVS namespaces, service keys and OTA state never enter the new partition. The converter reserves two blank pages for later settings and NVS garbage collection.

## Tests

```powershell
python -B test_migration.py

$serial = "D:/codex/raspiaudio-firmware/dist/web/SerialConfig/firmware"
$generator = "$env:IDF_PATH/components/nvs_flash/nvs_partition_generator/nvs_partition_gen.py"
python -B test_migration.py --catalog $catalog --serial $serial --nvsgen $generator
```

Without a catalog or generator the corresponding tests are explicitly skipped. The full run uses the standalone ESP-IDF 4.4 generator to cross-check V1 and V2 NVS input and V2 entries. Eleven test groups cover eleven source combinations, including swapped Proto and MnCast profiles, wrong recovery, ambiguous boot selection, corrupted app or NVS, interrupted writes, invalid SPIFFS, selecting favourite 19, zero volume, UTF-8 names, service disable flags, custom EQ, insufficient capacity, existing destinations, redaction and preservation of the original bytes. There is no physical migration or rollback claim.
