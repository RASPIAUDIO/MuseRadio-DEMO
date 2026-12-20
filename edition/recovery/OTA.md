# Muse Radio · GitHub updates for layout B

**[Publish a signed OTA release](PUBLISH-OTA.md)**

The Muse Radio S3 uses [layout B](layout-b.csv) for signed, user-approved updates. B24 and later can upgrade over Wi-Fi. B23 and older releases require a one-time [wired installation](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) of Recovery and the player. Keep a backup. Never flash the old application-only kit at `0x400000` on layout B.

## Listening and deciding

Use the instructions for the firmware **already on the radio**. B38 changes the confirmation controls for future updates.

### B38

| Screen | Lower dial | Upper dial | Original remote |
| --- | --- | --- | --- |
| Blue offer | Tap to review | Tap to postpone | Tap OK to review or Back to postpone |
| Orange confirmation | Tap once more to install | Tap to postpone | Tap OK to install or Back to postpone |

Wake a sleeping display first. Release the lower dial after a short click, wait until the orange prompt is visible, then make a new click. Holding a control or double-clicking through the transition cannot authorize the update. You have 45 seconds. Leaving the prompt or letting it expire postpones the installation. Pressing the upper dial to postpone leaves the volume alone. Once the banner is gone that dial can toggle mute again.

Only a confirmed update can start Recovery. Keep power connected until the player restarts. The release channel, daily lookup schedule and manual check command are unchanged.

### B24 through B37

1. Connect the radio to Wi-Fi. About 30 seconds after startup, the radio checks for a small signed release record. Further automatic checks are daily while the radio stays on. It retries network failures after an hour. The USB console command `ota check` checks sooner. It cannot grant consent.
2. A newer verified release puts a blue notice at the bottom of the playback display. Continue listening or **hold the station dial for 1.5 seconds and release** to review.
3. **Press the station dial again** to approve. The radio restarts in Recovery, downloads the selected version and checks it before writing. Leave the power connected. Press the volume dial to defer, or let the prompt expire in 12 seconds. Deferral lasts until the next daily check or reboot.
4. The local `/api/system` response includes firmware, layout, update, update_version and update_http. A 404 with `no_release` means the stable release has no layout B record. Neither a GitHub error nor a malformed record will launch an installation.

The volume dial stores the level to restore when muted. Press again to unmute. The station dial and the volume dial refer to the lower and upper controls respectively.

## Infrared controls from B26

The installed player handles confirmation. B24 and B25 still require the dial to upgrade. With B26 through B37 installed, hold **OK** for about two seconds and release while the update notice is visible. Wait for the review prompt, then tap **OK** again. **Back** or **Mute** postpones the offer without changing audio mute. A held key, stale key or expired prompt cannot approve an update. Physical controls remain available.

For the host decoder test run the command in [remote_test.cpp](lab/remote_test.cpp). For the GPIO test use a disposable Linux directory and the synthetic radio-art seed from [the lab guide](README.md#reproducing-the-lab).

```bash
unshare -Urn python3 -u "$REC/lab/remote.py" "$WEB" "$BUILD" "$SEED" "$EMU"
```

## Release contract

- Check `https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/latest/download/muse-b.v1`.
- Fetch `https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/download/muse-b-N/muse-radio-b.bin` only after local confirmation. N is the exact decimal build in the approved record. GitHub's latest stable release must point at this tag. A pre-release by itself does not move this channel.
- The release record is 121 bytes. It starts with ASCII MUSE-S3B, little-endian uint32 revision and size, then the 32-byte SHA-256 of the entire application file. Those 48 bytes carry a P-256 ECDSA signature over SHA-256. One byte gives its DER length, followed by 72 bytes of signature and zero padding. Both programs verify with [the pinned public key](ota/MuseTrust.h). The issuer controls the version and target. No GitHub token is on the radio.
- Keep the signing key private. The bench key is protected with Windows DPAPI for the current Windows user, outside the project. Provide a secure company backup before distributing devices tied to it. Do not regenerate the key for subsequent releases. A different signing identity requires coordinated trust migration.
- Prepare the player and signed assets locally. The signing tool rejects simulation targets, non-B layouts and mismatched versions. Use a new, empty release folder and a revision greater than the installed one.

### Initial B24 bench provisioning

The example below includes the initial Recovery build. For subsequent player updates, use the [release guide](PUBLISH-OTA.md). Skip `pin_image.py` and the rescue build for ordinary OTA releases.

```powershell
# From edition/recovery on the provisioned builder
$revision = 24
$build = "F:/mb23/build-b/muse_radio_squeezelite"
python prepare.py F:/mb23 $revision
python release.py --key "$env:LOCALAPPDATA/MuseRadioOTA/muse-b.dpapi" --build $build --number $revision --out F:/mr-recovery/release24
python pin_image.py "$build/firmware.bin"
python -m platformio run -e rescue
```

The two files to attach to a future stable GitHub release are **muse-radio-b.bin** and **muse-b.v1**. Retain the immutable version tag. Publish only after validating on the bench. Never distribute the bench emulator images, a flash backup, the merged PlatformIO file or a private signing key.

## Failure paths

Recovery verifies the signed request again and reads the saved list from LittleFS without formatting it. It stages the complete binary in PSRAM, checks SHA-256 and the S3 header, writes the player in blocks and reads the result back. It records the installed signed release before selecting the player. A failed transfer can return to the intact player. An interrupted write leaves Recovery selected and the signed request available for a cold retry. If offline, use the display's private access point and the exact local fallback file matching the installed version.

This is single-slot recovery. It cannot automatically roll back an authentic image that boots but fails later. Service access over USB remains necessary for a failed partition table or damaged Recovery. Neither the bootloader nor the table is updated over Wi-Fi.

## Checking for updates during playback

The original B36 player allocated a 12 KiB internal stack for each GitHub lookup. On the test Muse playing FIP, the first manual lookup reduced free internal memory from 21,767 to 8,919 bytes. The local HTTP endpoint and ping stopped responding, then the audio buffer ran dry. The USB console stayed responsive. The revised player uses a single sleeping worker with a PSRAM stack for the read-only lookup. Approval, flash operations and Recovery still run on their original paths.

To check for regressions, start FIP and run `python lab/radio_soak.py RADIO_IP --minutes 60 > fip.jsonl` from this directory. Replace `RADIO_IP` with the device's IPv4 address. Follow the initial automatic check with five `ota check` commands over USB, waiting for each to finish. Verify the update state and HTTP status separately from the stream. An unreachable release server must never interrupt playback.

The script samples the local API every five seconds and emits a final event count. Check that uptime advances, the station stays selected, the buffer stays nonempty and the audio error counters stay flat. HTTP failures are counted separately from audio events. This measures firmware telemetry and network reachability. It cannot certify the analog output or detect every brief interruption between samples.

## Emulator

Prepare the simulated player in a separate short build directory with `python prepare.py F:/mfx --fixture` and pin that player with `python pin_image.py F:/mfx/build-b/muse_radio_squeezelite/firmware.bin --fixture`. Build the `fixture` environment afterwards. This isolated B23 test sender/receiver pair uses the LAN-only test feed and the same public key, and installs the signed candidate from RELEASE. For the full suite, set BASELINE to the original build pinned to rescue and BUILD to the new player build. Set FIXTURE to the simulated build folder and RELEASE to the local release folder, in addition to the variables in [the migration guide](README.md). Run the tests from a disposable directory. The separate `probe` environment tests HTTPS in esp-emu with public GitHub data and no device backup.
