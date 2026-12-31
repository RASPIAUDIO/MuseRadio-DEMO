# Muse Radio S3 · Recovery B

**[B66 release notes and test results](B66.md)** · [Illustrated controls](../docs/guide/b62/) · [Install or update](../../README.md#install-b66)

From `edition/`, run `python recovery/prepare.py F:/muse66 66` in a fresh directory. B66 adds [direct radio stop and resume](../docs/guide/b62/#stop-mute-or-pause) and [LMS audio protection and diagnostics](B66.md#diagnosing-distortion). It keeps the [B65 wake sound](B65.md), [B64 source selection](B64.md), the signed Recovery B layout and the 5 MiB player slot. [B63 display and OTA checks](B63.md) still apply.

**[Publish a signed OTA release](PUBLISH-OTA.md)** · [B50 Smart Idle and tests](B50.md) · [B49 artwork and station refresh](B49.md) · [B48 calibration and measurements](B48.md) · [B47 release notes and tests](B47.md) · [Sound profile controls](B46.md)

See [GitHub OTA, signing and radio controls](OTA.md) and [B25 release verification](B25-TESTS.md). The [first migration results](RESULTS.md) describe the B23 prototype.

This branch targets devices provisioned for Recovery B. The Muse Radio unified firmware installer migrates compatible layouts to B. Legacy players use the original layout. **Do not run the public app-only updater against a layout B board.** Its 0x400000 destination is inside the new player. Do not use any automatically merged factory image from this build either.

[Sendspin Duplex guide](DUPLEX.md) · microphone or PC audio, local consent, verification and limits.

[Home Assistant technical guide](HOME_ASSISTANT.md) · optional encrypted Assist and station shortcuts in this same player.

[B41 radio controls and LMS diagnostics](B41.md) · [B40 custom startup image](B40.md) · [B39 buttons and Wi-Fi](B39.md) · [B38 update controls and voice tests](B38.md) · [B37 USB wake words](B37.md) · [B36 USB release, alarm and Wi-Fi setup](B36.md) · [B35 controls and emulator](B35.md) · [Illustrated voice setup](VOICE.md) · [B34 quiet speech tests](B34.md) · [B33 conversations and infrared controls](B33.md) · [B32 timers](B32.md)

## 8 MiB flash map

| Offset | Area | Capacity | Purpose |
| --- | --- | ---: | --- |
| 0x000000 | Existing S3 loader | 32 KiB | Leave intact |
| 0x008000 | Partition table | 4 KiB | Replace once during USB migration |
| 0x009000 | NVS | 20 KiB | Preserve in place |
| 0x00E000 | OTA selection | 8 KiB | Erased selects factory, valid OTA0 selects player |
| 0x010000 | Factory | 2 MiB | Recovery with local web upload |
| 0x210000 | LittleFS | 896 KiB | Copy from 0x310000 before changing table |
| 0x2F0000 | Core dump | 64 KiB | Copy from 0x3F0000 |
| 0x300000 | OTA0 | 5 MiB | Single player, ends at 0x800000 |

## Using the lab build

Hold the volume knob down while powering up for at least two seconds and release it once Recovery starts. If the known player is intact, press the knob again to start it. Otherwise join the isolated Muse-Rescue access point using the random password on the display, open http://192.168.4.1 and select the lab **player** firmware.bin. Keep power connected. No credentials or station files need to be uploaded.

Recovery holds the transfer in PSRAM, checks its length and pinned SHA-256, writes OTA0, reads it back and verifies it before selecting it. Recovery is selected while OTA0 is being changed. A power loss during writing can require uploading the same file again. There is **no second copy of the previous player**, no scheduled download and no automatic rollback on a valid image with a runtime bug. Manual recovery accepts an exact known image. GitHub updates require a signed, newer record. Boot health monitoring remains future work.

## Rebuilding the initial wired baseline

Start in this folder on the configured PlatformIO workstation. Use a short fresh build path. The staging script copies the existing source tree, disables the previous OTA entry and applies the local boot gesture to the copy.

```powershell
python prepare.py F:/mb24 24
python pin_image.py F:/mb24/build-b/muse_radio_squeezelite/firmware.bin
python -m platformio run -e rescue
```

The two required application images are `.pio/build/rescue/firmware.bin` and the player passed to pin_image.py. The two partitions.bin files must match. **Never install fixture on hardware.** It uses a simulated station instead of a private access point so that the same HTTP handlers can be exercised over TAP.

## Reproducing the lab

Use esp-emu 1.4.0, a Linux network namespace with TAP, Python and a separate interpreter with esptool installed. For the GPIO test keep the emulator's matching esp-emu-src/tools/cosim_tcp/wire.py in a sibling source tree. Build the synthetic filesystem using [the radio bench](../tools/bench-muse-radio-art.py) with its --seed option and mklittlefs instructions. Never use a hardware dump for testing.

Run `bash /path/to/edition/recovery/lab/run.sh` from an empty disposable directory. Set WEB to the folder containing the r35 bootloader, partitions.bin, boot_app0.bin, firmware.bin and squeezelite-beta22.bin. Set FIXTURE and RELEASE as described in OTA.md. Set BASELINE to the player directory pinned to the rescue build and BUILD to the candidate player directory. Set SEED to the synthetic sta-littlefs.bin, EMU to the executable and ROM_PYTHON to the esptool interpreter. Use absolute paths. Check that the generated seed contains Lab FM, Custom and the custom URL. A generic Wi-Fi-only filesystem may have the same size and filename but cannot test preset retention.

The fault model checks interrupted sector erases and short writes at every sector of the migration. Separate emulator boots exercise representative states. The ROM test repairs an erased partition table over emulated UART0 with esptool. The upload test takes a flash snapshot during a real emulated write, then cold-boots that snapshot. These tests do not model brownouts on real flash or verify Wi-Fi radio performance.

## One-time migration and fallback

Use wired ROM download mode. Identify the specific S3, read the entire 8 MiB, verify against the board, save the digest and protect the private backup outside version control. Reject unfamiliar layouts. The ordered plan in [layout.py](lab/layout.py) writes and verifies Recovery and moved data first. Clear both OTA selection sectors, then replace the table. Write and verify OTA0 before selecting it. Verify the bootloader and NVS as well.

The table sector is the one non-atomic step. If power fails while that sector is being rewritten, force hardware BOOT and restore via USB. After any uncertain interruption, use the matching full backup for that unit. Restore application and settings first, then the original selector, NVS and table last, and verify all 8 MiB before restarting. Never redistribute private backups.
