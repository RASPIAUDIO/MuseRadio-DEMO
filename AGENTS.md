# Vibe-code your Muse Radio

Start with the [B66 release notes and test commands](edition/recovery/B66.md) and the [illustrated user guide](edition/docs/guide/b62/). From `edition/`, build the release with `python recovery/prepare.py F:/muse66 66` in a new directory. Check the [LVGL display](edition/recovery/B62.md) and audio and wake counters when changing the render path. Keep the tested version and the spectrum prototypes distinct.

**B66 playback controls.** Run `python3 recovery/lab/b66_dial_test.py` from `edition/` on Linux or WSL. GPIO45 on the playback screen requests `MuseRadioTransport::Request::Toggle` for direct radio and a server pause toggle for LMS. Consume each release once. Keep screen wake, OTA prompts, selection, diagnostics and the Assist hold ahead of the playback action. GPIO48 mutes independently. Check the [three LCD states](edition/docs/guide/b62/#stop-mute-or-pause) and ensure a stop/resume cycle preserves the station, level and mute.

**LMS audio.** Before changing [sample packing](edition/targets/squeezelite-s31/components/squeezelite/output_pack.c) or the [gain guard](edition/targets/muse-radio/network_audio_components/muse_lms/gain_guard.h), run the [B66 undefined-behavior checks](edition/recovery/B66.md#reproduce-the-checks). Keep wide arithmetic for combined mono and crossfades. Check changes in `lms.clips` and `lms.limited` during the same passage. Both counts accumulate since boot.

From `edition/`, use `python firmware.py menu` to iterate on the menu at desktop speed. For the layout B front panel, start with [firmware.py simulate](edition/tools/emulator/README.md). The older 0x310000 lab instructions below only apply to the legacy layout. For [B50 Smart Idle](edition/recovery/B50.md), build with `python recovery/prepare.py F:/muse50 50` and test both active and silent USB audio before changing the screen policy. Preserve the original 9- and 19-field settings forms. For [B49 radio artwork and station migration](edition/recovery/B49.md), use `python recovery/prepare.py F:/muse49 49`. Run the artwork and URL tests linked there. Keep custom URLs intact and reject stale artwork when changing sources. For [B48 optional speaker calibration](edition/recovery/B48.md), use `python recovery/prepare.py F:/muse48 48`. Exercise `recovery/lab/room_test.cpp` and the profile emulator. Preserve local opt-in, two-channel validation, preview rollback, `muse_audio/room_v1` and headphone bypass. For the [B47 speaker EQ](edition/recovery/B47.md), use `python recovery/prepare.py F:/muse47 47`. Keep the two I²S slots and stereo headphone processing. Run `recovery/lab/mono_test.cpp` when changing the speaker route, filters or gain. For the [B46 sound profile selector](edition/recovery/B46.md), use `python recovery/prepare.py F:/muse46 46` and test `Settings → Audio → Sound profile`. For the [B45 release](edition/recovery/B45.md), build with `python recovery/prepare.py F:/muse45 45` from edition. Hold CHECK for 1.2 seconds for Settings.

**One starting point for ChatGPT, Qwen, Claude, Grok and coding agents** · Muse Radio ESP32-S3 · Muse Radio unified firmware · B66

[Copy the prompt](#give-this-to-your-agent) · [Hardware](#hardware-map) · [Audio codec](#es8388-field-guide) · [USB commands](#talk-to-the-radio) · [Build](#build-the-right-firmware) · [Fast tests](#test-in-seconds) · [Emulation](#run-the-firmware-without-a-radio) · [Installation](#put-it-on-a-radio)

## Give this to your agent

Open the [edition branch](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/codex/muse-radio-recovery-b) in your coding tool. In a chat, attach this file and the source tree or give the assistant repository access. A chat with no tools can propose a patch. Only an agent with the files and a working toolchain can run it.

Copy this block and change the first line. You can describe your idea in any language.

```text
My idea: Add a sleep timer with Off, 15, 30 and 60 minutes to System.
When time runs out, fade the station down, stop it and restore the
previous listening level for next time. Cancel the timer on source change.

You are helping me modify a RASPIAUDIO Muse Radio ESP32-S3, 8 MiB + 8 MiB.
Use https://github.com/RASPIAUDIO/MuseRadio-DEMO
Branch codex/muse-radio-recovery-b. Read the full guide first.
https://raw.githubusercontent.com/RASPIAUDIO/MuseRadio-DEMO/codex/muse-radio-recovery-b/AGENTS.md
If your context cuts off, reopen the relevant AGENTS.md sections by heading.
Work under edition/ for the board muse-radio-s3-squeezelite.
Check the revision and local changes. Keep my other edits intact.
Describe in plain language what the listener will see and hear.
Trace the real input, state, audio and display paths before you edit.
Implement a small change using the existing services and controls.
Keep standalone radio, USB speaker + mic + serial, Wi-Fi setup, AirPlay,
Sendspin, optional LMS, my presets and volume working. Respect the pin
map and the flash layout. Never include my credentials or private backup.
Run the relevant fast tests in this guide. Build and verify the edition.
If possible, run a targeted firmware simulation. Fix failures you introduce.
Show me the changed files, commands actually run, test evidence, remaining
app space, a short listening test and how to undo the change.
Label anything untested. If you cannot read the repo, ask for the files.
Leave flashing, erasing, publishing and hardware changes for my explicit
request. Answer in my language.
```

**Other first lines to try**

- “Add a large-print Now Playing view. Keep the clock visible, scroll long titles and fall back to the source icon when there is no cover.”
- “Let me give each preset a short name in System over Wi-Fi and USB. Preserve the existing station URLs and old files.”
- “Use the two microphone inputs for a sound level meter in diagnostics. Process locally, keep USB capture working and discard the samples immediately.”

The examples are project ideas. A voice assistant would also need a trigger, speech processing, a privacy choice and a path for the reply. Plugging in microphones alone gives you audio capture.

## B34 local integration

[Local wake detection](edition/targets/muse-radio/network_audio_components/muse_wake/README.md) runs one selected keyword at a time. Preserve physical activation on VOL, disarming on save and reboot, and the separation between detection and Assist audio. Use the host tests in `edition/recovery/lab` and check both System settings transports.

For B34 use `python edition/recovery/prepare.py F:/mb34 34` with a fresh build directory. Preserve the 28-socket network setting, use the [USB installer](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) and never write an old app at 0x400000 on layout B. Hold the station dial for 0.4 seconds to begin local capture and release to send. See the [illustrated voice guide](edition/recovery/VOICE.md).

Read [the Home Assistant guide](edition/recovery/HOME_ASSISTANT.md) before changing buttons or audio ownership. The B34 Recovery B build uses the same Squeezelite application. Follow `MuseHA.cpp`, `MuseHAProto.h`, `MuseHASpeech.h`, `UsbAudioService.cpp`, the playback footer and `edition/recovery/stage.py` for the dial and OTA precedence. Keep API keys USB-only and preserve the physical microphone gate. Test with `assist_test.cpp` and `duplex_sim.py` in an isolated namespace.

Read [B34 quiet speech](edition/recovery/B34.md) before changing WakePolicy.h or the Assist microphone path. Run wake_test.cpp and the two-turn Assist emulation with MUSE_TEST_QUIET_REPLY=1. Keep gain and pause handling limited to locally buffered automatic turns.

Read [B33 conversations and IR](edition/recovery/B33.md) before changing MuseHA.cpp or MuseRemote.h. Keep follow-ups opt-in and limited to explicit Assist requests after spoken playback. Test /api/remote over Wi-Fi and USB. Learned keys must never authorize OTA.

See the [B32 timer guide](edition/recovery/B32.md), [display message examples](edition/recovery/MESSAGES.md) and [B31 announcement tests](edition/recovery/B31.md). Keep local detection independent of optional server verification.

## Find the right code

This guide follows the [published Beta 22 source](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/v2.0-squeezelite-beta22). The working branch includes this guide. Check `git rev-parse HEAD` when comparing revisions. The default repository branch and the default PlatformIO environment can give you a different player.

**Directory key** · Commands below run from [edition/](edition/) unless stated otherwise. **M** means [targets/muse-radio](edition/targets/muse-radio/). **R** means [M/RadioV01](edition/targets/muse-radio/RadioV01/). Start at [R/RadioV01.ino](edition/targets/muse-radio/RadioV01/RadioV01.ino), search by symbol and follow the active compile flags. The same file contains older factory tests.

| I want to change… | Start here | Check next |
|---|---|---|
| Startup, pins, dials, CHECK, IR, jack, battery | R/RadioV01.ino · `setup`, `loop`, `consumeAdcButtonEvent`, `checkTapPending` | Search `attachHalfQuad`, `CLICK1`, `CLICK2`, `JACK_DETECT`, `ADC_BUTTON_REFERENCE` |
| Station lists, Wi-Fi, recovery portal | R/RadioV01.ino · `captiveHandle`, `RADIO_CATALOG_PATH`, `recoverAtomicFile` | R/data/ holds defaults. Preserve existing LittleFS files |
| Who owns the speaker | [R/AudioModeController.cpp](edition/targets/muse-radio/RadioV01/AudioModeController.cpp) | R/NetworkAudioService.cpp, R/UsbAudioService.cpp, `source toggle` handler in the sketch |
| Direct radio and shared I²S | [Audio.cpp](edition/targets/muse-radio/libraries/ESP32-audioI2S/src/Audio.cpp) | Same folder, MicRateAdapter.h. Check R/AudioPlaybackMonitor.cpp for diagnostics |
| Gain, mute, EQ, loudness | R/MuseVolume.h, R/MuseEqualizer.cpp, `refreshVolume` | M/network_audio_components/muse_lms/mixer.h, UAC volume mapping |
| Display, scrolling, spectrum, covers | R/PlaybackLayout.h, R/PlaybackDisplay.cpp, R/MusePicture.cpp, R/RadioMedia.h | R/PNG_FS_Support.ino, M/libraries/TFT_eSPI/User_Setup.h, sketch draw calls |
| USB audio or mic | R/UsbAudioService.cpp, M/components/espressif__usb_device_uac/tusb_uac/ | M/sdkconfig.defaults, M/sdkconfig.network-preview.defaults, `muse_usb_level.h` |
| USB setup and settings | R/MuseImprovSerial.cpp, R/DebugLog.cpp, [common/serial](edition/common/serial/) | [web/SerialConfig](edition/web/SerialConfig/), R/MuseSystemPage.h and R/MuseSystemWeb.cpp |
| AirPlay, Sendspin, Spotify | R/AirPlayService.cpp, R/NetworkAudioService.cpp, R/SpotifyConnect.cpp | M/network_audio_components/{airplay2,sendspin_sink,sendspin_lib,muse_noise_c}, M/components/cspot_component |
| LMS decoder or timing | [M/network_audio_components/muse_lms](edition/targets/muse-radio/network_audio_components/muse_lms/) · player.c, compressed.c, CMakeLists.txt | R/LmsOgg.cpp and the [shared player core](edition/targets/squeezelite-s31/components/squeezelite/) including pcm.c |
| LMS front panel | R/LmsBrowser.cpp handles logic, R/ListViewDraw.cpp paints, R/LmsBrowserService.cpp talks to LMS | Use the native renderer first, then the virtual buttons below |

The S31 directory supplies shared player code. All physical wiring and USB behavior here belong to the **S3 Muse Radio**. The Luxe, Proto, MnCast and S31 need their own board profiles.

## Hardware map

For [B60 Multiroom](edition/recovery/B60.md), build with `python recovery/prepare.py F:/muse60 60` from `edition`. The listener answers local discovery by default. Keep the opt-out persistent and guest playback scoped to the selected server. Run `recovery/lab/multiroom_test.cpp` and both paths in `recovery/lab/b56_pair.py`. Use `b60_stereo.py` on a two-orientation capture. Verify [Music Assistant pairing](edition/recovery/B59-TESTS.md) with `recovery/lab/b59_pairing.py --b60` in isolated emulation for the playback screen, the Settings header and cancellation after idle. Never log a PIN or expose it in the API. Check manual pairing with an idle Sendspin server on the receiver, a wrong code and a remembered pair. Preserve the USB and Wi-Fi pairing path.

For [B56 group playback](edition/recovery/B56.md), build with `python recovery/prepare.py F:/muse56 56` from `edition`. Run the paired emulator with and without `--jarvis` and with `--faults`. Preserve the wake preference and keep the pause local to the sender.

For [B55 amplifier modes](edition/recovery/B55.md), build with `python recovery/prepare.py F:/muse55 55` from `edition`. Use `MuseSpeaker::power` for the onboard speaker. A GPIO write alone cannot disconnect the PWM route. `MuseSpeakerDriver.h` uses MCPWM group 0 and a nonblocking ESP timer for the two experimental requests. Keep the LEDC backlight independent. After a successful mode change, `MuseSpeaker::takeNotice()` hands the rear-switch reminder to the display loop. Boot, preview and unchanged saves must stay quiet. Inspect `speaker_starting` and `speaker_error` before interpreting the route. Exercise startup cancellation with `edition/recovery/lab/speaker_test.cpp`. Read `speaker_mode` as a request and `speaker_pwm` as a routing flag. Neither measures the amplifier output. When adding a System form, check the per-profile route list in `common/serial/serial_settings.c` and exercise the serial handler as well as HTTP. See `recovery/lab/speaker_serial.py`.


[Muse Radio board photos and setup](https://forum.raspiaudio.com/t/muse-radio-installation-documentation/1091) · [Front panel drawing](edition/docs/guide/front.svg) · [RASPIAUDIO Muse library examples](https://github.com/RASPIAUDIO/Muse_library)

Board profile `esp32-s3-devkitc1-n8r8`, dual-core ESP32-S3 at 240 MHz, 8 MiB QIO flash at 80 MHz and 8 MiB octal PSRAM. All numbers below are **GPIO numbers**, with directions relative to the S3. Cross-check [the sketch](edition/targets/muse-radio/RadioV01/RadioV01.ino), [display setup](edition/targets/muse-radio/libraries/TFT_eSPI/User_Setup.h) and [build flags](edition/targets/muse-radio/platformio.ini) before touching pins.

| Resource | GPIO | Direction and meaning |
|---|---|---|
| ES8388 I²C | 18 SDA, 11 SCL | `Wire.setPins(SDA, SCL)`, then `Wire.begin()`. Codec at 7-bit `0x10` |
| I²S clocks | 0 MCLK, 5 BCLK, 16 LRCK/WS | Outputs to the codec. GPIO0 also selects the bootloader at reset |
| I²S playback | 17 DOUT | S3 → ES8388 DAC data input |
| I²S recording | 4 DIN | ES8388 ADC data output → S3 |
| Speaker enable / headphone sense | 46 PA, 10 JACK_DETECT | Class D uses a steady high. Two experimental modes use PWM when unmuted. Jack low means inserted |
| Native USB | 19 D−, 20 D+ | Shared USB Audio, microphone, serial settings and ROM download |
| USB presence / battery | 21 USB_DETECT, 13 BAT_GAUGE_PIN | Digital presence input, analog battery reading. Check calibration on hardware |
| Volume encoder | 42 A1, 3 B1, 48 CLICK1 | Quadrature inputs, active-low push. Normal path attaches **B1, A1** |
| Station encoder | 6 A2, 7 B2, 45 CLICK2 | Quadrature inputs, active-low push. Attaches **A2, B2** |
| Front buttons | 1 KEYs_ADC | One 12-bit resistor ladder. Choose the nearest reference if the difference is **under 250** counts |
| IR receiver | 47 | Active-low NEC input. See `remote` (RMT), `MuseRemote.h` and `readRemote`. The factory self-test still uses IRrecv |
| ST7789 SPI | 8 MOSI, 12 SCLK, 40 CS | HSPI write path, SPI clock set to 27 MHz by the build |
| ST7789 control | 39 DC, 9 reset, 41 backlight | Backlight active high. BGR, 240 × 320 native, rotation 1 gives **320 × 240** |
| Reserved control | 38 EN_4G | Existing output. Retain the board startup sequence |
| SD_MMC factory wiring | 14 CLK, 15 CMD, 2 D0 | One-bit factory test path. Check board revision before reuse |
| Default UART0 | 43 TX, 44 RX | Separate from native USB CDC. Check physical pads before attaching an adapter |

**Before adding anything** · GPIO0, 3, 45 and 46 are strapping pins. External pulls at reset can change boot behavior. Reserve GPIO26–37 for the module memory interface on this build. An unlisted pin is not evidence of an available pad. Verify routing, voltage, boot state and board revision first. See Espressif’s [S3 GPIO restrictions](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/peripherals/gpio.html) and [native USB wiring](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/peripherals/usb_device.html).

### What each button does

| Control | Normal operation | Inside LMS browser |
|---|---|---|
| 1 · sw0 · ADC 1863 | Preset 1, initially RFI | Home |
| 2 · sw1 · ADC 2355 | Preset 2, initially France Culture | Now Playing |
| 3 · sw2 · ADC 486 | Preset 3, initially FIP | Back |
| CHECK · sw3 · ADC 930 | Short press changes source. Hold 1.2 s for Settings. Use Actions for Sendspin or HA | Leave the selected player. An incoming stream can return to the previous local source |
| Upper dial | Turn for volume, press for mute, hold for wake mic (3 s if configured) or diagnostics (1.2 s otherwise) | Preserve volume access |
| Lower dial | Click to stop or rejoin live radio. Turn to browse up to 99 stations, then press to tune. | Click on Now Playing to pause or resume LMS. Turn to browse, then press to select. |

The ladder uses `ADC_11db` attenuation and averages eight readings 60 µs apart. The references are raw counts. The emulator's analog drive values are in millivolts. To diagnose a new board revision, temporarily enable `ADC_BUTTON_DEBUG` and record idle and all four buttons before changing thresholds.

The ADC task debounces and queues events. Reuse its short/long press distinction. An app that samples GPIO1 independently can consume a CHECK hold twice. IR codes are the low 16 bits of decoded frames. Look up `OK_rem` (`0x609F`), `MUTE_rem` (`0x807F`), `VOLP_rem` (`0x02FD`), `VOLM_rem` (`0x12ED`) and their consumers before remapping a key.

## Follow one sound from source to speaker

```text
Station stream → local decoder ───┐
USB host → speaker endpoint ──────┤
LMS → SlimProto → player/decoder ─┼─ selected playback → DSP → I²S TX 17
Sendspin / AirPlay receiver ──────┘                            ↓
                                                     ES8388 → PA or jack
Mic inputs → ES8388 ADC → I²S RX 4 → MicRateAdapter → USB capture
USB CDC ↔ Improv / settings / debug           (independent control path)
```

- **Source policy.** With LMS disconnected, CHECK alternates radio and USB. With LMS connected, Radio → USB → Squeezelite → Radio. From radio, tap twice to reach LMS. Allow USB waiting with a silent host. Buttons 1–3 can take you back to a station. [Detailed controls](README.md#browse-lms-on-the-radio).
- **Interruption.** AirPlay takes priority over Sendspin, then LMS, then the selected local source. Save local source and gain before takeover. LMS pause holds the player. Stop restores the local source and its level. Ignore late stop events from displaced streams. USB must remain enumerated during takeover. Exercise an idle host, reconnect, dropped stream and overlapping senders.
- **Direct playback.** MP3 and AAC station URLs run without LMS. AirPlay 1/2 also work without LMS. Sendspin uses a compatible server such as Music Assistant. Spotify Connect is experimental with an unresolved audio-key issue. Spotify via AirPlay tests AirPlay only. The ESP32-S3 has no Bluetooth Classic audio.
- **Library playback.** LMS can send PCM, WAV, AIFF, FLAC, Ogg FLAC, MP3, AAC, ALAC, Ogg Vorbis and Ogg Opus. Compare the negotiated decoder with the source file. In the published real-server run, M4A/AAC arrived as FLAC. Preserve incomplete input frames across reads, endian conversion and the final drain. Keep cspot/Tremor and FLAC’s private Ogg symbols separated as in muse_lms/CMakeLists.txt.
- **Audio budget.** LMS targets up to 24-bit / 96 kHz. Stereo uses two 32-bit slots, 8 bytes per frame, 768,000 bytes/s at 96 kHz. The DAC reads the top 24 bits. Playback owns the shared clock. Convert microphone samples to the USB rate in MicRateAdapter.h. The USB profile uses 16-bit PCM at 44.1 kHz, two playback and two capture channels. Keep USB feedback, mic and CDC alive. HID media keys and USB display are disabled here.
- **DSP.** B45 uses [Balanced](edition/recovery/B45.md) by default. Keep the explicit bypass marker, speaker routing, mute and output cap covered by [the level test](edition/recovery/lab/balanced_test.cpp). EQ centers in Hz are 31, 62, 125, 250, 500, 1000, 2000, 4000, 8000 and 16000. Check 44.1/48/88.2/96 kHz, left/right independence, flat bypass and low-volume loudness. Preserve headroom on boosts. Keep network calls, flash writes, drawing, image decoding and large allocations out of audio callbacks.
- **Screen.** Keep scrolling titles, a 120 × 120 JPEG/PNG cover, elapsed time or LIVE, spectrum and icon fallback. Standard USB audio lacks cover and song metadata. FIP metadata and images can arrive independently. Drop stale artwork after a source change. Repaint dirty rectangles including old text bounds. Avoid a full QR redraw on every poll.

### Add a feature without blocking playback

1. **Input.** Queue an intent from `keyb`, a dial, IR, USB or a web handler. The existing `serialPreset` and `checkTapPending` atomics demonstrate the control-to-loop handoff. Keep the final action in the same path for physical and virtual presses.
2. **State.** For a new receiver, check `audioModeCanActivate` when advertising availability. Acquire with `audioModeTryActivate`. Only submit PCM for the current `audioModeGeneration`. Release on stop, cancellation, timeout and failed start. In `chooseMode` the complete order is AirPlay → Sendspin → LMS → USB when eligible → experimental Spotify → radio. Only the first three use receiver-session restoration.
3. **Timing.** `audioModeBegin(1500)` sets the station resume guard in milliseconds. `playRadio` on core 0 rechecks `audioModeRadioReady()` around station changes and `audio.loop()`. A timer should compare elapsed ticks with unsigned subtraction and cancel on owner change. Sleeping in the loop would delay reconnects and button handling.
4. **Memory.** `startPeripheralTask` puts button, battery, jack, IR and backlight tasks on core 1, using PSRAM stacks when available. Keep flash writes out of those tasks. Budget internal RAM for Wi-Fi, DMA and USB. The PNG workspace alone is about 47 KiB. Check the largest free block as well as total memory before adding another image buffer.
5. **UI.** Expose one state through the existing API. Update the embedded page, any serial route permission and the mock response together. Keep the physical control usable when Wi-Fi is down. Check at 390 px and on the 320 × 240 display.

## ES8388 field guide

Use the [Everest ES8388 datasheet, §§6.2–6.3](https://media.digikey.com/pdf/Data%20Sheets/ITW%20Chemtronics/ES8388.pdf) for bit definitions. Use `ES8388_Init`, `ES8388_ApplyMicHardwareClean`, `ES8388_ApplyMicProcessingProfile`, `museCodecSpeed` and `refreshVolume` in [the sketch](edition/targets/muse-radio/RadioV01/RadioV01.ino) for this board. The bus address, register address and value are three different numbers.

**Notation** · Every byte in the following tables is hexadecimal. The sketch mixes bases. `ES8388_Write_Reg(25, 0x04)` writes **register 0x19**, while register `0x25` would mean decimal 37. The debug parser uses base 0. Write hex with an explicit `0x` prefix and avoid zero-padded decimal input.

- `ES8388_Write_Reg(reg, value)` sends register then data to `0x10`. **Zero** is a successful Wire status. `ES8388_Read_Reg(reg, &value)` uses a repeated start and returns **true** on success.
- The recursive `codecMutex` protects access. Protect whole multi-register transitions, keep matched channels together, check errors and reapply the current route/volume. Queue changes from callbacks. A raw write bypasses the state cached by the firmware.
- `audio.setPinout(5, 16, 17, 0, 4)` means BCLK, WS, TX, MCLK, RX in that order. The S3 is clock master. With 256 × Fs MCLK and 64 × Fs BCLK, 48 kHz gives 12.288 and 3.072 MHz. At 96 kHz expect 24.576 and 6.144 MHz.

### Boot sequence, register=value in write order

| Stage | Bytes in `ES8388_Init` |
|---|---|
| Reset, mute, power, slave mode | `00=80 00=00 19=04 01=50 02=00 08=00 04=C0 00=12 01=00` |
| LMS DAC format, clock and mixers | `17=00 18=02 26=09 27=80 2A=80 2B=80 2D=00` |
| DAC gain, mono, outputs, phase | `1B=00 1A=00 1D=20 04=3C 1C=10` |
| ADC off, then clean differential mic setup | `03=FF` then `03=00 09=77 0A=FC 0B=02 0C=10 0D=02 0E=30 10=00 11=00` at default gain |
| ADC gain and processing | `10=00 11=00`, then the **natural** row below |
| Digital restart, ADC and DAC unmute | `02=55 03=00 02=F0 02=00 0F=20 19=00` |
| Initial outputs | PA off until routing and volume are known, then `2E=0F 2F=0F 30=21 31=21`. Jack sensing and saved gain take over |

Treat this as a trace for debugging. Replaying a reset sequence while streaming can cause a loud transient. Start bench tests muted at low gain.

| Runtime event | Expected change |
|---|---|
| Sample rate | `museCodecSpeed` writes both `0D` and `18` to `02` at normal speed or `22` above 50,000 Hz. Update the cached speed only after both writes succeed |
| Headphone jack inserted | PA low, `1D=00`, `04=0C`, `1C=04` at initial sense or `08` on hot plug. Stereo OUT2 uses `30/31`, OUT1 zero |
| Internal speaker | PA controlled by MuseSpeaker, `1D=20`, `04=30`, `1C=14` initially or `18` on hot unplug. Mono mix with right inversion. OUT1 uses `2E/2F`, OUT2 zero |
| Mute and volume | `19=04` mutes, `19=00` unmutes. `1A/1B` digital attenuation in 0.5 dB units. `2E–31` analog steps of 1.5 dB. Preserve sequencing in `refreshVolume` |

[MuseVolume.h](edition/targets/muse-radio/RadioV01/MuseVolume.h) maps 0 to mute, 1–94 to fine steps and the final six clicks to 1.5 dB steps. Analog nonzero codes stay between 3 and 33 decimal. `ReceiverLevel` limits the first remote gain to prevent a jump. Test a stored high sender volume against a quiet radio, local knob changes, host mute and restoration. Keep the 31-step legacy conversion.

### Microphone profiles

The input stage uses differential stereo, mic bias on, index 7 (+21 dB) on both PGA nibbles, 32-bit I²S words, normal phase, HPF on and unity digital gain. The processing profiles below are separate from physical routing. ALC means automatic level control.

| USB command | `12` | `13` | `14` | `15` | `16` |
|---|---|---|---|---|---|
| `mic natural` · ALC and codec gate off | 38 | B0 | 32 | 06 | 00 |
| `mic voice` | E2 | 54 | 66 | 0F | 00 |
| `mic gate` | E2 | A0 | 12 | 06 | C3 |
| `mic musevoice` | F8 | 30 | 57 | 06 | 89 |
| `mic softgate` · also enables the USB gate | E2 | 54 | 66 | 06 | 5B |
| `mic auto` | E2 | 64 | 77 | 0F | 00 |

## Talk to the radio

In normal boot, open the **running** USB CDC port at 115200 with newline termination. Close Chrome’s serial session first. Send `help` to enable diagnostic text for 30 seconds. An Improv packet switches back to binary replies. Release the terminal before reopening the configurator. Find the handler at `muse_usb_debug_command` in the sketch. Each code span below is one command, with placeholders in angle brackets.

| Purpose | Commands |
|---|---|
| Inspect first | `help`, `mic help`, `mic regs`, `mic status`. The dump covers **0x00–0x16**, excluding DAC registers |
| Simulate controls | `preset 1`, `preset 2`, `preset 3`, `source toggle`, `volume +`, `volume -`, `volume mute` |
| Network services | `airplay2 on`, `airplay2 off`, `sendspin on`, `sendspin off`. `sendspin token` reveals a private pairing secret |
| Hardware baselines | `mic clean`, `mic muse`, `mic previous`. Read back the registers and use the processing table above |
| Input | `mic gain <0..8>`, `mic bias on`, `mic bias off`, `mic route diff`, `mic route line1`, `mic route line2` |
| Transport and filters | `mic fmt 32`, `mic fmt 16`, `mic hpf on`, `mic hpf off`, `mic phase normal`, `mic phase invl`, `mic phase invr`, `mic phase invboth` |
| Software gate | `mic usbgate on`, `mic usbgate off`, `mic usbgate 500 220` for open/close thresholds |
| Expert bench only | `mic reg <register> <value>` writes **any** register. Read the current state first. `bootloader` reboots into download mode and interrupts audio |

For a mic check, save the original register dump privately, try `mic clean`, `mic gain 7`, `mic natural`, then `mic regs`. Check both channels with actual microphones. Recheck the software gate separately. If playback changes rate during a test, verify **both** clock registers. The clean baseline writes `0D=02` and is best applied while idle.

## Settings and persistence

- **Wi-Fi** · Open `http://<radio-ip>/system` for everyday controls. Use `/advanced` over Wi-Fi for the player, audio, network, hardware, read-only NVS and console views. A read-only probe is `curl -fsS http://<radio-ip>/api/system` after substituting the address. Compare `audio.source`, `codec`, `input_rate`, `output_rate`, `sync`, `short_writes`, `buffer_events` and `lms.connected` before, during and after a handover.
- **USB** · Improv handles onboarding. The settings client sends permitted requests to the local web server through CDC. Follow [MuseImprovSerial.cpp](edition/targets/muse-radio/RadioV01/MuseImprovSerial.cpp) → [serial_settings.c](edition/common/serial/serial_settings.c) → [MuseSystemWeb.cpp](edition/targets/muse-radio/RadioV01/MuseSystemWeb.cpp) → [MuseSystemPage.h](edition/targets/muse-radio/RadioV01/MuseSystemPage.h). Add only the necessary route to the Muse allowlist. Keep `/advanced` Wi-Fi only.
- **Forms** · GET `/setup`, `/rescan`, `/system`, `/api/system`. POST `/api/display`, `/wifi/save`, `/wifi/forget`, `/radio/save`, `/radio/pick`, `/radio/clear`, `/radio/defaults`, `/api/lms`, `/api/airplay`, `/api/sendspin`, `/api/sendspin/token`, `/api/sendspin/forget`, `/api/sound`, `/api/restart`. The System handlers validate the local host and require `X-Muse-Settings: 1` on Wi-Fi modifications. Follow `allow()` and the existing browser requests. Keep those checks intact. Sound uses `enabled`, `loudness` and all ten `b0` through `b9` integers in −12…+12 dB.
- **LittleFS** · `/wifi.json` and older `/ssid`, `/pwd` are private. Preserve `/radio_catalog.csv` (name, category, country and URL separated by pipes), paired `/nameS` and `/linkS`, `/station`, `/volume100` and migration from `/volume`. Reuse atomic recovery and deferred volume saves. GUI preset 1 maps to index 0.
- **NVS** · Inspect `muse_audio` and `sendspin` readers and writers. Give new settings a safe default on an existing unit. Test first boot and a second read after restart. Never post flash dumps, pairing tokens, Wi-Fi files or live user data in issues.

## Build the right firmware

Start with a short local path, Git, Python 3.11 and a few GiB of free space for compilers, components, caches and temporary files. The first build needs network access. Install [protoc 3.20.3](https://github.com/protocolbuffers/protobuf/releases/tag/v3.20.3) and put its `bin` directory on PATH. The bundled cspot component generates nanopb sources even if you never use Spotify. The `protoc` executable and Python `protobuf` package are separate dependencies. On Windows the generator invokes `python` by name, so set PATH for this shell too.

Windows PowerShell recipe from a **new** parent directory, using an isolated Python environment outside the Git checkout.

```powershell
git clone --single-branch --branch codex/muse-radio-recovery-b https://github.com/RASPIAUDIO/MuseRadio-DEMO.git muse
py -3.11 -m venv muse-venv
$py = (Resolve-Path .\muse-venv\Scripts\python.exe).Path
$env:Path = (Split-Path -Parent $py) + ";" + $env:Path
Set-Location muse/edition
protoc --version
& $py -m pip install platformio==6.1.19 protobuf==4.25.3
python -c "import google.protobuf,sys; print(sys.executable,google.protobuf.__version__)"
& $py -c "import json,pathlib,sys; p=pathlib.Path('toolchains.local.json'); p.open('x').write(json.dumps(dict(platformio=dict(python=sys.executable))))"
& $py firmware.py list
& $py firmware.py build muse-radio-s3-squeezelite
if ($LASTEXITCODE -ne 0) { throw 'Read build/muse-s3-muse_radio_squeezelite.log' }
& $py firmware.py verify muse-radio-s3-squeezelite
```

For an existing checkout, keep your virtual environment. Run from `edition/` with its Python. If `toolchains.local.json` already exists, preserve its other sections and update only `platformio.python` to the absolute interpreter path. A minimal file is `{"platformio":{}}` when the invoking Python already has PlatformIO. Linux users can use `python3 -m venv ../muse-venv`, activate it with `source ../muse-venv/bin/activate`, install the same PlatformIO and protobuf versions and run the same Python commands with `python` in place of `& $py`. Never commit machine paths.

### How the pieces fit together

1. [boards.json](edition/boards.json) resolves `muse-radio-s3-squeezelite`. [firmware.py](edition/firmware.py) sets `PLATFORMIO_BUILD_DIR`, launches PlatformIO, packages an application image, verifies it and stages the web tools. Pick this one target. The source snapshot contains only part of the multi-board workspace.
2. [platformio.ini](edition/targets/muse-radio/platformio.ini) uses `muse_radio_squeezelite` → `muse_radio_network_preview` → `muse_radio_radio_and_more`. Plain `pio run` selects the older default. For compile-only work use `python -m platformio run -d targets/muse-radio -e muse_radio_squeezelite`. This bypasses the wrapper's package and bench paths. Use the wrapper again for verification or simulation.
3. Pioarduino **55.03.38**, Arduino-ESP32 **3.3.8**, ESP-IDF **5.5.4**, GNU C++20 and the Xtensa compiler come from that profile. [dependencies.lock](edition/targets/muse-radio/dependencies.lock) records IDF components. Preserve the local libraries and [framework include script](edition/targets/muse-radio/scripts/framework_includes.py). `MuseHTTPClient.h` avoids a conflicting HTTP client. The bundled ESP32-audioI2S is based on 3.4.5 with local changes. Keep the environment name intact because [CMake](edition/targets/muse-radio/CMakeLists.txt) and [the sketch component](edition/targets/muse-radio/RadioV01/CMakeLists.txt) select components by build directory suffix.
4. Check `ENABLE_MUSE_NETWORK_AUDIO=1`, `ENABLE_MUSE_LMS=1`, `ENABLE_USB_AUDIO=1`, `ENABLE_USB_MIC=1`, `ENABLE_USB_DEBUG_CDC=1`, `AUDIO_ENABLE_I2S_RX=1`, `ENABLE_USB_MEDIA_KEYS=0`, `ENABLE_USB_DISPLAY=0`, `ARDUINO_USB_MODE=0`. Speaker, feedback, microphone and CDC exhaust the available non-control IN endpoints in this profile. Do not copy a USB display or HID proof-of-concept descriptor.
5. The sketch overrides older version strings for this profile. Look for `Squeeze-b22` on the device, `2.0-squeezelite-beta22` in Improv and the manifest, and `muse_beta22` in the LMS component. Only coordinate a version bump for a requested release.

**Outputs** · The first run can spend several minutes at `Reading CMake configuration` while the IDF component manager fetches dependencies. Check `targets/muse-radio/managed_components/` for progress. The log lives at `build/muse-s3-muse_radio_squeezelite.log`. Under `build/muse-s3-muse_radio_squeezelite/muse_radio_squeezelite/` find `firmware.elf`, `firmware.bin`, `firmware.factory.bin`, `partitions.bin` and `flasher_args.json`. Under `dist/web/SerialConfig/firmware/muse-radio-s3-squeezelite/` find `manifest.json`, `upgrade.json` and the hashed application. Verify checks the image, SHA-256, chip, slot and sector erase boundaries against a synthetic flash. It cannot inspect a connected radio.

[Partition source](edition/targets/muse-radio/partitions-network-preview.csv) · **r35 layout** · 8 MiB total

| Label | Offset | Length | What to preserve |
|---|---|---|---|
| nvs | `0x009000` | `0x005000` | Settings and pairing state |
| otadata | `0x00E000` | `0x002000` | Boot selection |
| spiffs | `0x310000` | `0x0E0000` | LittleFS uses this partition label |
| coredump | `0x3F0000` | `0x010000` | Crash information, potentially private |
| app0 | `0x400000` | `0x400000` | Only application slot in this table |

The published [Beta 22 app](edition/releases/beta22/application-fcd6f280eafb9f99.bin) is **4,150,432 bytes**, leaving **43,872 bytes** before the 4 MiB limit. SHA-256 `fcd6f280eafb9f99d3f7162c644f5cc1b7f2e223d2699dbb6d67c10c37a1303a` identifies that release file. A local rebuild can differ. Measure yours. The gap below LittleFS is outside app0. If size grows, inspect the map and [component sizes](edition/docs/muse-edition/components.csv) before adding assets or dependencies.

```powershell
& $py -c "from pathlib import Path; import hashlib; b=Path('build/muse-s3-muse_radio_squeezelite/muse_radio_squeezelite/firmware.bin').read_bytes(); print(len(b),'bytes,',4194304-len(b),'free, SHA256',hashlib.sha256(b).hexdigest())"
```

## Test in seconds

**Native tests** · For the fastest iteration, edit portable code and run the matching executable. Save a full device build for an integrated change. Use Bash on Linux or WSL with g++ and run from `edition/`. No board, Wi-Fi, cross-compiler or credentials needed. The two defines select the LMS path and enable the host EQ implementation. The last executable checks incremental drawing against a clean repaint and emits PPM previews.

```bash
set -eu
d="$PWD/targets/muse-radio"
r="$d/RadioV01"
t="$PWD/tools/lms-view-sim"
out="$(mktemp -d)"
cd "$out"
for name in handover mic volume usb-level eq-rates; do
  extra=""
  case "$name" in
    handover) extra="$r/AudioModeController.cpp" ;;
    eq-rates) extra="$r/MuseEqualizer.cpp" ;;
  esac
  g++ -std=c++17 -DMUSE_EQ_HOST_TEST -DENABLE_MUSE_LMS=1 -I"$d/libraries/ESP32-audioI2S/src" -I"$d/tests/audio-mode" -I"$r" "$d/tests/audio-mode/$name.cpp" ${extra:+"$extra"} -o "$name"
  ./"$name"
done
g++ -std=c++17 -I"$t" -I"$r" -I"$d/libraries/TFT_eSPI/Fonts" -I"$d/libraries/ArduinoJson/src" "$t/check.cpp" "$r/LmsBrowser.cpp" "$r/ListViewDraw.cpp" "$r/SettingsMenu.cpp" "$r/UiTheme.cpp" -o check-screen
./check-screen
echo "$out"
```

Expect handover and stale-stop tests, mic rate conversion, 10,201 volume combinations, USB range, EQ at four rates and **43** matching browser views. See [audio tests](edition/targets/muse-radio/tests/audio-mode/) and [screen simulator](edition/tools/lms-view-sim/). Add a failing case here first for logic bugs.

**Settings UI** · Install Node.js, npm and desktop Chrome. Run these commands from `edition/` on the OS with Chrome installed.

```sh
npm install --prefix build/muse-browser playwright-core
node tools/check-muse-ui.cjs
```

[The headless test](edition/tools/check-muse-ui.cjs) extracts the embedded HTML, mocks responses, exercises r35 and Beta settings and checks Advanced at 390 and 1200 px. Screenshots land in `build/muse-browser/`. A passing mock does not verify serial transport or persistent writes.

## Run the firmware without a radio

Use Linux x86-64 or Ubuntu under WSL2. Run the wrapper build first. The benches combine the generated factory image, partition table, verified application and a **synthetic** LittleFS volume. They check the manifest version and hash. An application-only release ZIP lacks the build directory needed by these scripts.

### Prepare a private lab once

Use Bash in `edition/`. You need Git, curl, tar, Python with venv, FFmpeg (including libmp3lame, libopus and libvorbis), iproute2, util-linux and [mklittlefs](https://github.com/earlephilhower/mklittlefs). Check that `unshare -Urn` and `/dev/net/tun` work on your machine. Use a disposable Linux VM if network namespaces are unavailable. Keep TAP inside the namespace so the test cannot take over a real LMS session.

```bash
lab="$HOME/muse-lab"
mkdir -p "$lab"
python3 -m venv "$lab/venv"
"$lab/venv/bin/python" -m pip install numpy
git clone --branch v1.4.0 --depth 1 https://github.com/espressif/esp-emulator.git "$lab/esp-emu-src"
(
  set -eu
  cd "$lab"
  base=https://github.com/espressif/esp-emulator/releases/download/v1.4.0
  bundle=esp-emu-1.4.0-x86_64-unknown-linux-gnu
  curl -fLO "$base/$bundle.tar.gz"
  curl -fLO "$base/SHA256SUMS"
  grep -F "$bundle.tar.gz" SHA256SUMS | sha256sum -c -
  tar -xzf "$bundle.tar.gz"
  test -x "$bundle/esp-emu"
)
unshare -Urn sh -c 'test -c /dev/net/tun && ip link set lo up'
```

The scripts expect the directory names above. Use the [1.4.0 binary release](https://github.com/espressif/esp-emulator/releases/tag/v1.4.0) with its matching `tools/cosim-tcp.py` and `tools/cosim_tcp/` Python modules. Check the extracted path if an archive tool adds a directory.

### Generate the dummy filesystem

These values are virtual lab fixtures. Keep them separate from any real radio. Run from `edition/` with a fresh `lab` directory as above. Size **917504** is `0xE0000`. Use the three files below only. The Windows check used PlatformIO `tool-mklittlefs` 1.203.210628.

```bash
mkdir -p "$lab/sta-fixture"
printf '%s' '{"networks":[{"ssid":"myssid","pwd":"mypassword"}]}' > "$lab/sta-fixture/wifi.json"
cp targets/muse-radio/RadioV01/data/{radio_catalog.csv,screenV.png} "$lab/sta-fixture/"
mklittlefs -c "$lab/sta-fixture" -b 4096 -p 256 -s 917504 "$lab/sta-littlefs.bin"
test "$(wc -c < "$lab/sta-littlefs.bin")" -eq 917504
```

If you built under Windows, PlatformIO may already have `%USERPROFILE%\.platformio\packages\tool-mklittlefs\mklittlefs.exe`. You can run that executable from PowerShell with the same flags and Windows paths, then copy `sta-littlefs.bin` into the Linux lab. The harness injects it at `0x310000` only in the emulator image. The emulator's separate virtual AP option is set by the scripts themselves. Do not copy real Wi-Fi credentials into a fixture.

### Run a focused regression

Run one at a time. The scripts use an isolated TAP network `10.89.0.0/24`, co-simulation TCP port 5604, virtual codec address `0x10` and an I²S probe on **GPIO17**. Keep Python assertions enabled. Use absolute paths for `--lab`.

```bash
lab="$HOME/muse-lab"
run_muse() {
  unshare -Urn "$lab/venv/bin/python" -u tools/bench-muse-edition.py --lab "$lab" "$@"
}
run_muse --codec mp3 --rate 44100 --depth 16 --seconds 7 --exercise
run_muse --codec mp3 --rate 44100 --depth 16 --mp3-vbr
run_muse --codec wav --rate 96000 --depth 24
run_muse --codec aiff --rate 96000 --depth 24
unshare -Urn "$lab/venv/bin/python" -u tools/bench-muse-browser.py --lab "$lab"
```

- [Audio bench](edition/tools/bench-muse-edition.py) · Inspect `build/bench/muse-edition-*/boot.log`, captured WAVs and console output. Require the intended codec, expected rate, stereo peaks at **997 Hz** and **1543 Hz**, return to radio at EOF and process exit 0. For PCM, WAV and AIFF omit `--exercise` to check exact frame counts. Five seconds at 96 kHz means 480,000 frames per channel. A frequency match alone can miss a truncated ending.
- More `--codec` choices are `pcm`, `flac`, `ogf` (Ogg FLAC), `alac`, `aac` (ADTS), `m4a` (AAC), `ogg` (Vorbis) and `opus`. Use 16-bit fixtures at 44.1 or 48 kHz for lossy codecs, 48 kHz for Opus. Exercise lossless audio at 16/44.1 and 24/96. Use `--output-dir` to separate repeated runs.
- [Browser bench](edition/tools/bench-muse-browser.py) · Virtual ADC1 and GPIO6/7/45 exercise offline CHECK, connection, selection, return and disconnect. Look for `PASS` including second-track selection and preset restoration. The parent starts the `--panel` child itself. Running that flag alone waits for a control file that the parent creates.
- **Evidence boundary** · Both scripts use deterministic test peers. For real LMS, select the Muse in [Lyrion Music Server](https://lyrion.org/), ungroup it, play fixtures and compare server conversion settings, the announced capabilities, actual stream format and device diagnostics. [Published results](edition/MUSE-RESULTS.md) separate direct decoding, Lyrion 9.0.3 negotiation and physical testing. Emulation cannot confirm acoustic quality, electrical levels, jack polarity on a new PCB, Wi-Fi range, host USB enumeration or proprietary-service authentication.

**Station display and covers** · Run [the radio regression](edition/tools/bench-muse-radio-art.py) in its own isolated lab. Use its `--seed` option and the LittleFS packing instructions at the top of the file. The test checks a retired RFI preset, a custom URL, an ICY logo that initially fails and a live LMS track with alternate artwork. Run with `unshare -Urn` and the lab Python as above.

## Put it on a radio

**Only when asked to flash** · Identify the physical model and existing layout first. Keep a full 8 MiB backup private and outside any server root. For a known r35-compatible Muse, an application update writes only app0. If the partition table differs, stop the application-only path and use the supported [installer and migration instructions](README.md#install-b66). Never use a generated emulator flash dump on a real device.

1. For a custom build use `python firmware.py serve --port 8767` from `edition/`, then open [local SerialConfig](http://127.0.0.1:8767/SerialConfig/) in desktop Chrome. For a published build use [RaspiAudio Apps](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3). Check the displayed target and version.
2. Connect a data cable. Close other serial clients. With the radio off, depress the recessed BOOT switch inside the headphone jack with a suitable slim tip, power on, then release. Select the **bootloader** port in Chrome. Leave **Erase all** off to preserve compatible settings.
3. Wait for write **and** verification. Restart normally. Reconnect to the running device, which may have a different port, and check its version, presets and settings. For rollback use the [r35 instructions](edition/MUSE-SQUEEZELITE.md) on the compatible layout.
4. For a code-only rollback review `git diff` and revert your own commit on your branch. Keep unrelated work, device data and published releases intact.

### Acceptance checklist

| Change | Minimum check before calling it done |
|---|---|
| Input or display | Native list test, browser bench, then physical dial direction, press vs hold, presets, missing image, long title and changing digits |
| Audio or DSP | Native audio tests, direct decoding at relevant rates, mono speaker and stereo jack at low volume, silence and end of track |
| USB | Play and capture simultaneously while System remains responsive. Check host ↔ knob volume and mute, disconnect and reconnect |
| Handover | Start from radio and from USB. Interrupt with each receiver. Try pause, stop, CHECK, packet loss and a second session. Compare gain, uptime, buffer counters and network reachability |
| Settings | Headless tests, Wi-Fi and USB save/readback, restart, old files preserved, invalid input rejected, no secrets in logs |
| Any firmware change | Build the named target, verify the package, report app bytes and free space, review `git status --short` and `git diff --check` |

### When something breaks

| Symptom | First things to inspect |
|---|---|
| No LMS menu | Query `/api/system`. Check `lms.connected`, host, `browser_available`, discovery and server HTTP access. A disconnected player intentionally skips the menu |
| Wrong version or absent feature | Check the branch, environment suffix, `ENABLE_MUSE_LMS`, active sketch overrides and generated manifest. Rebuild through the wrapper |
| Sound distorted after switching | Compare source rate, I²S rate, both speed registers and mic conversion. Check short writes and underruns before changing buffer sizes |
| USB selected with no sound | Check host playback and mute, source ownership, jack detect and PA. A silent or idle host is valid |
| Blank System over USB | Inspect the route allowlist and reply, release other CDC clients, check the visible panel dimensions. Test disconnect/reconnect |
| Emulator fails before boot | Verify all three build images, manifest, checksum, `sta-littlefs.bin` length, executable path, TUN and namespaces. Keep the first error and boot log |
| Clean checkout fails | Check the build log, `protoc --version`, `python -c "import google.protobuf"`, dependency download access, free disk and path length. Retain the component lock and inherited flags |

**Useful references** · [User guide and screen walkthrough](README.md) · [Muse Radio hardware](https://raspiaudio.com/product/muse-radio/) · [Community discussion](https://forum.raspiaudio.com/t/muse-radio-squeezelite/1099) · [Squeezelite-ESP32 upstream](https://github.com/sle118/squeezelite-esp32) · [ESP-IDF 5.5 S3 I²S](https://docs.espressif.com/projects/esp-idf/en/v5.5.4/esp32s3/api-reference/peripherals/i2s.html) · [Improv Serial](https://www.improv-wifi.com/serial/) · [Sendspin](https://www.sendspin-audio.com/)

When a change affects wiring, commands, profiles, test paths or user-visible behavior, update this guide and the relevant README section together. Include the tested revision and distinguish a simulated result from a listening test.
