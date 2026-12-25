# B59 · On-screen Sendspin pairing tests

## What failed in B58

An unpaired Muse could already be connected to Music Assistant when it requested a six-digit code. The receiver advertised a display but kept the digits only while waiting for a second Muse in **Join group**. The emulator reproduced the missing prompt on the stock B58 player.

B59 keeps the existing front-panel invitation flow. A separate, short-lived prompt handles external requests. The display task draws it on the playback screen or in the status bar while navigating. It uses no new network endpoint or stored setting.

## Results

These tests used an isolated network with esp-emu 1.4.0, an ESP32-S3 guest, synthetic speech and aiosendspin 12.1.1. They did not connect to a real Home Assistant server or to a physical speaker.

| Test | Result |
| --- | --- |
| B59 during internet radio | Read all six digits from the emulated SPI display, submitted them to the server and confirmed a paired connection. The source stayed on radio. |
| Settings open | Held CHECK via the emulated button ladder. The server accepted the six digits read from the header. Settings stayed open and the header returned to the source name. |
| Idle clock, then cancel | The screen woke for the code. Cancelling removed it without saving a pairing. |
| Code handling | The code was absent from sampled system status and console logs. Host tests passed for malformed input, leading zeros, replacement, clearing and the two-minute fallback across timer rollover. |
| Two B59 radios with idle Sendspin servers | First pairing, synchronized PCM, leave, rejoin without another prompt, stop and local playback passed. |
| B59 sending to B58 | Front-panel pairing, synchronized PCM and return to radio passed. |
| Faults | A wrong digit prevented audio. An initial transport failure retried successfully. The standard image rejected a missing token, reconnected a saved pair and returned to solo radio after receiver loss. |
| Signed OTA | Explicit approval, decline, timeout, interrupted write and cold retry, damaged download rejection, boot and mute restoration passed. |
| USB installer | 64 automated checks passed, including upgrade from B58 with settings and station storage retained. |

The tests for the external code used the standard player. Multiroom dial tests used separate emulator builds with virtual controls. No virtual controls are in the distributed firmware.

## Reproduce the display test

Build from `edition` with `python recovery/prepare.py F:/muse59 59`. Use the private Linux lab described in [the engineering guide](../../AGENTS.md#run-the-firmware-without-a-radio) with Pillow installed. Set `LAB` to the emulator directory, `WEB` to the installer’s S3 firmware directory, `BUILD` to the directory containing the B59 player and partition table, `SEED` to the dummy lab filesystem and `SPEECH` to a local synthetic MP3. Use absolute paths.

Run each case in a fresh empty directory. The test reads the PIN from display pixels, so it needs no debug command to fetch a credential. The generated images and flash snapshots belong in the private lab.

```sh
script="$EDITION/recovery/lab/b59_pairing.py"
for option in "" "--menu" "--clock --cancel"; do
  work=$(mktemp -d)
  (cd "$work" && unshare -Urn "$PYTHON" -u "$script" "$LAB" "$WEB" "$BUILD" "$SEED" 20 "$SPEECH" $option) || exit 1
done
```

Use `--b58` with a B58 build to reproduce the original missing code. For a live check, follow the [pairing instructions](../../README.md#set-up-airplay-and-sendspin). Never send a code or pairing token to support.

## Build

The player image is 5,125,168 bytes, leaving 117,712 bytes in the 5 MiB app partition. The USB and signed OTA distributions use the same player. [Release notes and digest](B59.md)
