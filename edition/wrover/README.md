# WROVER development notes

For the original **MnCast B67**, use the [public guide](../../README.md) and [B67 build steps](RELEASE.md). The older B64 examples below use a different virtual partition layout.

## B64 lab profiles

**Emulator builds only.** Muse Luxe, Muse Proto and the original MnCast use the Muse Radio B64 audio engine on a classic dual-core ESP32 with 4 MiB of flash and 4 MiB of PSRAM. Each target has its own output circuit, inputs and controls. The normal S3 build and public installer keep their existing target selection.

The ESP32-S31 uses a separate build and partition layout.

## Build and run

From the `edition` directory on Windows, with Python and PlatformIO installed, choose a short, unused directory outside the checkout.

```powershell
# Build all three players by default
python firmware.py lab-wrover F:/w64o

# Optional single-target rebuild
python firmware.py lab-wrover F:/w64o --board muse-luxe
python firmware.py lab-wrover F:/w64o --board muse-proto
python firmware.py lab-wrover F:/w64o --board mangacast-wrover
```

The [build script](build.py) stages the shared sources in that directory. It requires the complete edition checkout, including the Squeezelite libraries. The [toolchain](platformio.ini) uses Arduino ESP32 3.3.8 with ESP-IDF 5.5.4. Each `emulation/<board>/` directory contains a virtual flash image with blank settings, a `bench.json` manifest with lengths and hashes, and debug symbols. Run the [isolated ESP-EMU bench](lab/README.md) under WSL or Linux. The [peripheral tests](lab/driver/README.md) and [browser checks](portal/README.md) can also run independently.

For signed update tests, follow the [offline preparation guide](ota/host/README.md) instead. Build, prepare and verify all three players together by default. Recovery and the initial flash image are assembled separately for each model.

**Never flash `virtual-4M.bin` to an existing player.** The [audio lab partition table](wrover-lab.csv) places the player at `0x10000`. The [signed OTA bench](ota/README.md) puts Recovery there and the player at `0xC0000`. Use the [legacy settings converter](migrate/README.md) and assembler for a disposable virtual chip. A first installation on real hardware will require a verified backup, a board revision check and a one-time wired migration.

## Controls

| Task | Muse Luxe | Muse Proto | MnCast |
|---|---|---|---|
| Play or pause the radio | Tap Play | Tap the button | Click the encoder |
| Leave a network source | Tap Play | Tap the button | Click the encoder |
| Adjust volume | Tap – or + | Use the settings page | Turn in VOL mode |
| Change station | Hold – or + for one second | Hold for one second to advance, or pick any preset in settings | Hold the encoder for one second to enter TUNE, then turn. Hold again for VOL. |
| Read status | Settings page and source LED | Settings page | SH1106 OLED, 128 × 64, plus the settings page |
| Configure Wi-Fi and presets | Wi-Fi or serial adapter | Wi-Fi or serial adapter | Wi-Fi or serial adapter |
| Audio output | Analogue only | I²S speaker amplifier | Analogue DAC by default, or optical S/PDIF after restart |

The original **Muse Proto** profile uses a single active-low button on GPIO0. The I²S amplifier receives clocks on GPIO5 and GPIO25 and data on GPIO26. GPIO21 enables it during playback and goes low on mute or stop. The profile leaves the gain pin and optional peripherals untouched. Older radio sketches with extra buttons or a screen can supply [saved settings](migrate/README.md), but their extra controls are outside this profile.

The MnCast also accepts supported NEC remote commands. The [pin table and revision notes](lab/driver/README.md) explain the ES8388 on Luxe, the PCM5102A on MnCast and why GPIO33 must stay an input. Check the Luxe jack wiring before physical use. The original 4 MiB profile and the 8 MiB V2.5 design differ.

## Muse Luxe status LED

In **Now playing**, use **Status LED** to set brightness over Wi-Fi or USB. The default is 10%. Set it to 0% to keep the light off. The player remembers your choice. The settings page shows the estimated battery voltage when available.

| LED | Meaning |
|---|---|
| Green | Internet radio |
| Blue | AirPlay |
| Purple | Sendspin |
| Cyan | LMS |
| Orange blinking | Connecting to Wi-Fi or setting it up |
| Red | Audio initialization or radio playback error |
| White pulsing | Update check or restart into Recovery |
| Off | Radio paused or brightness set to 0% |

## What runs locally

* The device plays internet radio with 18 factory presets. A migrated list can be longer. The station name stays separate from its current ICY track. The bench uses only synthetic local MP3 and AAC streams.
* The B64 audio arbiter, decoders, transitions, volume policy and stereo EQ run in the guest. The output gain applies to every source after the Multiroom tap. Volume zero mutes both samples immediately. A restart ramps from silence.
* Flat is the default profile. Balanced, Warm and Speech are available for comparison. Their curves come from Muse Radio and have no acoustic calibration for these three products.
* LMS, AirPlay and Sendspin are network inputs. A server taking over playback can release the output back to the local station. The Sendspin pairing code is available over the local serial connection and on the MnCast display during pairing.
* The [settings page](portal/README.md) handles volume, EQ, stations, Wi-Fi, LMS, Multiroom and manual updates from GitHub on the signed layout. [MnCast B75](B75.md) also checks automatically and offers updates on the OLED with two separate clicks for review and approval. A USB-to-UART adapter carries serial configuration only. There is no USB sound card or native Spotify Connect entry on these boards.

## Optical output on MnCast

1. In local Wi-Fi settings or the USB serial configurator, open **Now playing → Audio output**.
2. Choose **Optical (S/PDIF)**. Check the saved choice and the **Active now** indicator. The current stream keeps playing on its existing output.
3. Restart the virtual MnCast. To go back to the jack, select **Analog (DAC)** and restart again.

The two outputs are exclusive. Optical mode holds the PCM5102A clocks low and routes the existing I²S transmitter to GPIO4. The [encoder](board/Spdif.h) converts the final stereo mix to consumer IEC 60958 PCM. Local volume, mute and EQ still apply. Multiroom receives PCM before local gain and encoding. Each stereo sample uses four 32-bit words. The serializer runs at twice the audio sample rate for a wire rate of 128 times the stereo sample rate. Standard rates below 32 kHz use integer sample repetition to reach a supported rate. This is PCM playback, without Dolby or DTS passthrough. Luxe and Proto have no optical setting.

See the [optical tests](lab/README.md) for wire decoding, sample-rate changes and mute. The emulator cannot establish optical power, jitter or lock on a particular receiver.

The final GPIO4 run decoded 1,944,576 subframes across 18 captures with no parity errors. It covered MP3 at 44.1 kHz, AAC at 48 kHz, mute with the carrier running, two LMS cycles, Sendspin and AirPlay via RAOP. After an interrupted update, [Recovery](ota/README.md) reinstalled the player and the virtual receiver decoded the original left and right test tones on GPIO4 with the saved optical setting.

## Memory and scope

The following measurements come from the earlier Luxe and MnCast builds. Use the [signed asset verifier](ota/host/README.md) to check space for each new build.

| GitHub-target B64 | Player bytes | Recovery bytes | Free in player slot |
|---|---:|---:|---:|
| Muse Luxe | 3,360,560 | 638,112 | 47,312 B |
| MnCast | 3,359,008 | 638,128 | 48,864 B |

The [signed layout](ota/README.md) reserves 720,896 bytes for Recovery and 3,407,872 bytes for the player. The general audio bench reports more free space in `application_free` because its single-player layout has no Recovery. Only the signed slot limits apply to updates. There is no space for a second complete player.

The radio input ring holds 196,605 bytes, about 12 seconds at 128 kbit/s. AirPlay reserves 352 decoded slots. LMS uses 288 KiB for the stream and 384 KiB for PCM. The incoming Sendspin audio quota is 448 KiB with 850 ms of priming. Its advertised share fits more than a second of 48 kHz stereo 24-bit PCM. Playback follows the source sample rate. The optional fixed 48 kHz resampler allocates its workspace only on demand. LMS and Sendspin keep text metadata and skip JPEG retrieval. These options apply to the classic ESP32 build.

Hosting a group also requires a local delay line, a staging buffer and outgoing packet slots. The 48 kHz pipeline needs about 1.21 MB before transport costs. A host checks for 1,472 KiB free in PSRAM, including a contiguous block of at least 480 KiB, before attempting a connection. Free memory alone cannot guarantee successful allocation when the heap is fragmented.

The lab targets cover stereo I²S and MnCast optical playback. The Luxe microphone input remains reserved. The S3 colour display, artwork, Assist, wake detection, microphone sharing, automatic calibration, alarms and full LMS menu browser are outside this build. The [4 MiB Recovery experiment](ota/README.md) uses a separate partition table and a simulated update service. There is no public OTA feed for these images. These tests do not change the existing production firmware or its saved settings.

## Reproduce the checks

Follow the [bench setup](lab/README.md) to define `bench` and the Python environment. Run this from the same isolated test setup for each board.

```bash
for board in muse-luxe muse-proto mangacast-wrover; do
    bench "$board" complete --provision --icy --lms-cycles 2 --guest --sendspin --airplay-python "$ATV"
done
```

The test starts with blank settings, joins an isolated Wi-Fi network over the UART setup protocol and inspects both I²S slots. It checks MP3 and AAC, two LMS interruptions with remote mute and unmute, temporary group access, PIN pairing, Sendspin and an AirPlay stream from pyatv. It verifies the local station after each remote source releases the output. The AirPlay check uses a synthetic RAOP sender and the receiver's AirPlay 2 information endpoint.

**Muse Proto.** The isolated B64 audio test passed the sequence above, including the GPIO0 and GPIO21 checks. Four [legacy migration and signed OTA tests](ota/README.md#verification-report) preserved the converted settings. The GitHub-target player is 3,306,080 bytes with 101,792 bytes left in the update layout.

**Earlier Luxe and MnCast runs.** Both passed the full sequence. After the last handoff the Luxe returned to local volume 38 and the MnCast to 40. Both reported zero missed radio buffers, short writes, LMS underruns and Sendspin losses. In a separate AirPlay run, each virtual I²S output provided 6.04 seconds of consecutive 830 Hz tone on both channels. The receiver reported zero late frames, underruns, overruns or gaps in both runs. These are short virtual tests with an emulated sender clock. Testing an Apple sender and sustained playback on a real network remains necessary.

In the separate [two-player bench](lab/README.md#testing-two-players-together), each player starts with a different station. Discovery and sharing must replace the guest's output with the host's tone. Ending the group must restore its original tone. The bridge only carries the two virtual players' discovery and Sendspin traffic. No external audio server synchronises the players. The following snapshots were taken on the earlier analogue-only B64 build.

| Host → guest | Radio input | Host internal RAM free | Host PSRAM free |
|---|---|---:|---:|
| MnCast → Luxe | MP3, 44.1 kHz | 98,707 B | 385,700 B |
| MnCast → Luxe | AAC, 48 kHz | 98,651 B | 223,656 B |
| Luxe → MnCast | MP3, 44.1 kHz | 99,335 B | 385,892 B |
| Luxe → MnCast | AAC, 48 kHz | 99,195 B | 225,572 B |

Memory values are snapshots during sharing. Both players reported zero missed radio buffers, short writes and Sendspin losses in these snapshots. The measurements verify digital handoff. Speaker alignment, analogue levels, acoustics, real Wi-Fi timing and long-run stability still require physical tests.
