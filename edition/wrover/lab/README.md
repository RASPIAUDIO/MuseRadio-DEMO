# WROVER audio bench

Test a complete Muse Luxe, Muse Proto or MnCast application with ESP-EMU. Each run uses a private network namespace, disposable 4 MiB flash, virtual ESP32 pins and locally generated sound. The serial monitor connects to an emulator socket. No computer speaker, microphone, serial adapter, music service, or physical board is involved.

**Keep these images off physical players.** In the standalone bench the app starts at `0x10000`. The MnCast OTA/audio test below uses a separate simulated Recovery layout. Installing it over an older Squeezelite layout would overwrite the recovery partition. This bench intentionally refuses S3 images, legacy layouts and non-empty user NVS images.

## Prerequisites

Build the virtual images with [build.py](../build.py) from a Windows checkout. The default builds all three models. Use `--board muse-proto` for a Proto-only run and restrict the Linux loop below to that model. The paths in these examples use `F:/w64o` for the build directory. The separate [signed OTA bench](../ota/README.md) uses model-specific Recovery images, converted test settings and two signed versions. It has its own instructions for testing migration and power cuts.

```powershell
# From edition
python wrover/build.py F:/w64o
```

Run the tests from `edition` under Linux or WSL2. Requirements include `unshare -Urn`, TAP and iproute2, ffmpeg, Python 3.11 or newer, `esp_idf_nvs_partition_gen`, NumPy and Pillow. Use the same `aiosendspin` environment as the Muse Radio B64 pairing bench for the optional Sendspin tests. AirPlay playback uses pyatv 0.18 in its own interpreter.

Set `LAB` to a directory with `esp-emu-1.4.0-x86_64-unknown-linux-gnu/esp-emu` and `esp-emu-src/tools/cosim_tcp/`. The Linux paths below match the development bench. All invocations require a new or empty output directory.

```bash
PY="$HOME/muse-test33/bin/python"
LAB=/mnt/d/muse-s3-emulation
ATV="$LAB/net-venv/bin/python"
BUILD=/mnt/f/w64o/emulation
OUT="$(mktemp -d)"
bench() {
    local board="$1" test="$2"
    shift 2
    unshare -Urn "$PY" -Bu wrover/lab/smoke.py --lab "$LAB" \
      --image "$BUILD/$board/virtual-4M.bin" --board "$board" \
      --output "$OUT/$board-$test" "$@"
}
for board in muse-luxe muse-proto mangacast-wrover; do
    bench "$board" radio --radio-only
    bench "$board" lms
    bench "$board" first-run --provision --icy --lms-cycles 2
    bench "$board" streaming --guest --sendspin --airplay-python "$ATV"
done
```

## MnCast B67 playback screen

The SH1106 shows the station or input at the top next to the volume. The title and artist have their own scrolling lines. When a stream has no track information, the station name stays prominent. Turning the encoder in tuning mode still shows the station list. Wi-Fi setup and pairing take priority over the playback screen.

The 16 bands show the actual stereo mix after EQ. The display task handles analysis and peak decay at up to 12.5 frames per second. Muting or pausing clears the graph. The LED brightness setting has no effect on the OLED.

On MnCast, `--sendspin` also restarts the emulated server with its saved identity and pairing before streaming audio. The test requires a synchronized, authenticated reconnection with one stored record and no second PIN. It sends a title and artist before the first PCM block, then schedules a second track with unknown duration. Check both OLED text regions in `sendspin-orbit.png` and `sendspin-dusk.png`. On hardware, verify that `audio.source` is `sendspin` and `sendspin.playing` is true. An authenticated idle connection is normal while the local radio owns playback.

The player uses metadata from LMS, Sendspin, AirPlay and internet radio. For ICY streams, it splits `Artist - Title` at the first separator. For supported Radio France stations, a background HTTPS request looks up the current track or programme. This lookup requires a valid clock and sufficient free memory. Expired data disappears automatically.

Build the private player with `python wrover/lab/voice.py F:/mn67 --public <public-key.der> --version 67` from the edition directory. The private key stays outside the build. Use `--icy` with the smoke test to check the metadata split and inspect `icy.png`. The emulator reads the OLED pages again at mute and resume. The standalone tests in `test_mncast_music.cpp` and `test_mncast_tracks.cpp` exercise the frequency response, text clipping and metadata expiry.

### MnCast B74 Bluetooth pacing checks

Run `python3 -B wrover/lab/test_bt_callbacks.py` and `bash wrover/lab/test_mncast_bt.sh` from `edition` under Linux. The callback test runs the real Bluetooth renderer against a simulated DMA queue of 14 × 192 frames. It holds callbacks for 68–108 ms, delivers the backlog and checks sample ordering and continuity at 44.1 and 48 kHz. A separate 200 ms stall should increment the DMA counters even though the input queue never overflows. These tests do not emulate the Bluetooth radio link.

On a physical player, compare a direct switch from a station with a switch from active AirPlay. Use the same Bluetooth source and programme for both. In `/api/system`, read the `bluetooth` counters before and after each run. `pcm_frames` counts incoming stereo frames and `output_frames` counts accepted playback frames. `drops` tracks full queues and timed-out writes. `stale` counts expired blocks of the active stream. `dma_gaps` and `dma_missed` count gaps and missed DMA descriptors between successful Bluetooth writes. `max_rx_gap_ms` is the longest time between successive callbacks in the same stream since boot. A zero drop count alone cannot establish continuity.

The renderer aims for 136 ms of audio in the existing PSRAM queue at startup. It starts sooner for short blocks filling most of the queue, or after 140 ms for a short clip. This trades a little startup latency for more tolerance of uneven packet delivery. Pairing and digital silence still leave active AirPlay playback alone.

### MnCast B73 development checks

For the WROVER Bluetooth build, use these additional tests before a hardware run.

- Run `bash wrover/lab/test_airplay_close.sh` under Linux. This tests the real TCP receive task with a socket pair and a simulated scheduler. It stops partial and idle reads, checks that only the receiving thread closes the client and delivers one packet across multiple receive polls. This test does not decode ALAC.
- Run the isolated bench separately with `--ptp-dropout` and `--ptp-no-lock` plus `--airplay-python`. The first requires audio through a temporary clock loss and a return to the original master. The second keeps sending RTP without the selected master. The receiver must release the output after 15 seconds without rendered audio, log `AP2 stalled` and resume radio. Deliberate pause suspends the timer. Digital silence carried by valid audio blocks is progress.
- Run the normal switch test below as a separate session. On hardware, also check Music Assistant in Automatic mode with TCP/ALAC and Bluetooth A2DP. A source label alone cannot establish playout. Look for an increasing played count and ask the listener about sound quality.

With this build, `/api/system` includes `boot.idf` (ESP-IDF reset reason) and `boot.raw0` and `boot.raw1` (ROM codes for each CPU). If the RTC memory survived the restart, `boot` may also contain the last sampled uptime in milliseconds, previous and current source, free internal memory and metadata poll count. The snapshots are sampled twice a second and at observed source changes. They contain no titles or credentials and do not write flash. For a suspected panic, capture UART at 115200 baud without asserting DTR or RTS and retain the exact build's ELF file.

Use `--airplay-to-sendspin --icy` with `--airplay-python` and the MnCast DAC image in the isolated lab. The test pairs a Sendspin server, starts AirPlay and measures a stereo 830 Hz signal. Sendspin should remain available. Preloading a title must leave AirPlay playing. Starting a supported Sendspin stream should close the old session, switch both channels to 1770 Hz at 48 kHz, update the OLED twice and play through the late AirPlay disconnect. Stopping Sendspin should restore the 997 Hz radio fixture. This test checks a direct switch without first returning to radio.

### MnCast B72 checks for Bluetooth and the OLED

The MnCast Bluetooth profile renders the SH1106 on core 0 every 80 ms. The ALAC reader and I2S writer remain on core 1. If the panel task cannot be allocated the main loop still updates the display. Compare changes in `spectrum_analyses` (new PCM windows analyzed) and `spectrum_frames` (changed lower pages successfully sent) over the same period.

During AirPlay, connecting or sending zero samples leaves the stream running. The first non-silent A2DP block of a new Bluetooth stream requests the normal AirPlay stop before taking the audio output. Disconnecting Bluetooth returns to the local station. Sendspin and LMS keep their priority. The Bluetooth status distinguishes `connected`, `started`, `blocked` and `playing`. Check the `pcm_blocks` and `airplay_takeovers` counters alongside the current audio source.

- Run `bash wrover/lab/test_mncast_bt.sh` and `python3 -B wrover/lab/test_bt_callbacks.py` for preemption, silence, lease loss and reconnect coverage.
- Use `--radio-only --meter` with the normal MnCast ESP-EMU image and `--airplay-python`. Check the synthetic 830 Hz carrier on both I2S channels, changes in the OLED spectrum and automatic radio return.
- Use `--radio-only --bt-airplay` with the **isolated TLS fixture** and the same sender. Bluetooth injection begins at the decoded PCM callback. Verify the switch from AirPlay at 44.1 kHz to 1,200 Hz at 48 kHz, followed by radio at 44.1 kHz. Never install this fixture.
- On hardware repeat the transition with Music Assistant in Automatic and a real phone. Check that the first speaker stays audible during silent Bluetooth pairing, then verify the switch on Play, radio return on disconnect, AirPlay restart, Sendspin authentication and volume. The emulator does not model Bluetooth RF traffic or the CPU load of a real TCP/ALAC transfer.

### Reading the B67 OLED diagnostics

Compare two snapshots of `/api/system` while playing music at nonzero volume. Check `oled`, `spectrum_frames` and `spectrum_peak`. The counter only advances when at least one lower page changes and all writes for the frame succeed. The peak is the strongest band from 1 to 16, or zero when clear. Steady tones can leave a frame unchanged. These counters confirm I²C output. Only a visual check can confirm the physical panel's appearance.

On supported Radio France stations, `track_time` is the player clock in Unix seconds. A value near uptime means the clock is not synchronized. `track_polls` counts lookup attempts. In the B73 development build, `track_deferred` counts half-second checks postponed for lack of memory. With Bluetooth and external TLS allocation, a lookup requires at least 20 KiB of internal RAM, a 4 KiB contiguous internal block and 256 KiB free PSRAM. Both the HTTP response and the JSON tree live in PSRAM. The host parser test needs the ArduinoJson 7 headers from the player build. `track_status` shows the last HTTP status, zero before the first attempt, or a negative value during connection or on failure. `track_bytes` counts response bytes. Check the actual title and artist separately, and compare the audio loss counters over the same period.

## MnCast memory probe

The optional bench script stages an independent player under a **new directory**. It instruments the copy in the staging tree, leaving the normal player unchanged. It takes the existing lab public key. It neither opens a serial port nor programs a board.

```powershell
python -B wrover/lab/memory_probe.py F:/wm65 --public F:/wrkeys/test.der
```

In the WSL setup above, keep the same `bench` function and set the input directory to the separate probe build.

```bash
BUILD=/mnt/f/wm65/emulation
OUT="$(mktemp -d)"
bench mangacast-wrover four --radio-only --memory-probe-mib 4
bench mangacast-wrover eight --radio-only --memory-probe-mib 8
```

Read `memory_probe` in the output directory's `system.json`. All capacities are in bytes. The flash field comes from the SPI device size query. For this ESP32 build with 2T disabled, the PSRAM field comes from the driver's chip ID interpretation. The ordinary heap, internal heap and DMA-capable blocks are reported separately. DMA-capable memory overlaps the internal heap. Do not sum those fields.

The probe reserves one 32 KiB window at the top of the four MiB mapped address space. On a four MiB device that reservation alone can appear in the Himem pool. It is not extra memory. On an eight MiB device the startup test writes different patterns to two high pages of its own allocation, remaps them one at a time through the same window and checks every word. `verified` requires both pages to survive and the pool to return to its initial size. No mapping is changed by a status request. A simulated result cannot establish which chip is fitted on a real MnCast. Do not flash the emulator image.

## What each run checks

An earlier Luxe run logged a timeout while closing the AirPlay event listener. Playback had zero late frames, underruns, overruns or gaps and the station resumed. Repeated AirPlay connections on the same boot still need a separate check.

- The firmware connects to the private Wi-Fi fixture, requests the test station and returns its identity and settings over HTTP.
- **Muse Luxe** watches writes to the ES8388 on I²C address `0x10`, presses VOL+ and PLAY, simulates inserting and removing a jack and checks GPIO21.
- **Muse Proto** uses the single GPIO0 button, the I²S output and the GPIO21 amplifier enable. The fixture checks mute, unmute, stop, resume and a long press to change preset. No OLED or I²C codec is expected.
- **MnCast** reconstructs the SH1106 pages sent to `0x3c`, turns the encoder, clicks it and sends demodulated NEC pulses to GPIO21. It checks digital mute on both audio slots and the return of the tone. MnCast GPIO33 belongs to the battery monitor.
- The virtual UART must identify as `esp32-wrover`, return the same page as Wi-Fi, read back volume and change and restore a sound profile. An unauthorised Wi-Fi request for the Sendspin PIN must fail.
- The bench saves and selects a second station, switches from 44.1 kHz MP3 to 48 kHz AAC and returns to the first preset.
- Use `bench mangacast-wrover radio-repeat --radio-only --radio-cycles 5` to repeat this switch on one boot. Each round requires a new AAC request and checks both tones at their expected rates. The log shows free RAM and PSRAM after returning to MP3. Measure real-time DMA losses on physical hardware, since the emulator does not model CPU load accurately.
- Without `--radio-only`, the guest must discover the local LMS fixture, send HELO, play a different MP3 via SlimProto, then return to the original station and restore its local volume.
- `--lms-cycles 2` repeats that transition. The test server sends a Q16 level of 16384, waits for level 76, mutes both output slots for at least half a second, restores the level and requires the LMS tone to return. Each cycle ends with the original station at the local volume.
- `--icy` adds in-band metadata every 2048 audio bytes. The first preset must keep its own name while reporting the track title separately. The MnCast bench saves the OLED frame as `icy.png`.
- `--provision` starts with blank NVS and uses the serial settings protocol for the initial preset and Wi-Fi network. Other runs seed just the lab credentials and first preset in the `mw64` namespace.
- `--guest` tests discovery opt-out, channel selection, duplicate invitations and a temporary guest connection. This checks access control, not synchronization between two speakers.
- `--sendspin` tests dynamic PIN pairing through the virtual UART and a 48 kHz stream. The pairing client reads the PIN in memory and checks that Wi-Fi cannot retrieve it.
- `--airplay-python` streams a generated WAV through pyatv's RAOP transport. The default bench checks the AirPlay 2 receiver's RTSP response to `GET /info`. These checks do not certify every AirPlay 2 mode.

The RAOP sender's packet scheduler and NTP replies share the guest clock through a private file descriptor. A PC running faster than the virtual receiver can otherwise overrun its buffer or move audio deadlines into the past. The receiver and I²S path run unmodified in the simulated chip. The bench requires six consecutive seconds of the seven-second tone on both channels and the station's return. It rejects missing `AP2 playout totals` in `uart.log` and any late frames, underruns, overruns or gaps reported at teardown.

### MnCast AirPlay 2 clock interruption

Run the following command inside the isolated bench with a MnCast build that exposes AirPlay counters.

```bash
bench mangacast-wrover ptp-loss --radio-only --airplay-python "$ATV" --ptp-dropout
```

The sender plays a 19-second 830 Hz tone. For nine seconds the selected PTP master stops sending timing packets while another master advertises a 300 ms offset. The media packets continue. The test requires the sequence **PTP locked → PTP holdover → PTP locked** with increasing played-block counts, 18 consecutive seconds of the tone on both I²S channels and a return to the original station. The teardown must show zero late frames, underruns, overruns and gaps.

For a real sender, compare the `airplay` object at `/api/system` before and during silence. `received`, `decoded` and `played` separate network activity from audio delivery. The receiver can write zeroes to the DAC when it lacks playable audio, so `audio.receiving` alone cannot establish that the track is audible. `PTP holdover` means the receiver is using the last measured offset of the same master. Its relative timing can drift until fresh clock data arrives. See the [B72 hardware measurements](../B72.md#verification) for Music Assistant and Bluetooth coexistence.

## MnCast B72 · Music Assistant in Automatic mode

Run `bash wrover/lab/test_airplay_tcp.sh` from `edition`. The test compiles the player’s C timing loop against a simulated queue and clock. It plays 352-sample stereo blocks at 44.1 kHz, crossing an RTP timestamp wrap. One case delays 18 packets over a second and resumes normal delivery without refilling the queue. B71 stayed silent on that timeline. B72 must deliver the last 1,000 frames. A separate burst refills the queue, where the normal late-frame drain must still win. The test also checks pause, seek and master changes.

For hardware acceptance leave Music Assistant on **Automatic**. Check `airplay.transport`, `codec` and `sync` during playback. Repeated samples of `played` and `spectrum_frames` must advance beyond five seconds. Check `late`, `underruns` and `overruns` as well. `queued` counts waiting frames. `error_us` is the latest scheduling error (negative is late). `tcp_work_us` measures accumulated wall time processing TCP frames, including preemption. `recoveries` counts live-edge adjustments. `extra_us` is any resulting local delay, capped at 500 ms per timeline. A nonzero delay can offset this player from a group until the next reset of the timeline. Stop playback and verify that the previous station and volume return. Repeat on the **native Sendspin player** with its original pairing.

## Checking the MnCast optical output

Use the Linux variables and `bench` function above with a build that includes the MnCast output selector.

```bash
bench mangacast-wrover spdif --radio-only --optical
bench mangacast-wrover spdif-sources --optical --lms-cycles 2 --guest --sendspin --airplay-python "$ATV"
```

The first boot checks ordinary PCM on GPIO26 and selects optical over Wi-Fi. ESP-EMU writes only the disposable `test.bin`. The next boot loads that copy and captures the serialised S/PDIF stream from GPIO4. Serial settings are also switched off and back on while optical stays active. Run `--provision` separately.

The optical radio fixtures have different tones on the two channels. MP3 carries 997 Hz on the left and 1511 Hz on the right at 44.1 kHz. AAC carries 1370 Hz on the left and 2099 Hz on the right at 48 kHz. The transport uses two 32-bit I²S slots at twice the source sample rate. Each stereo sample occupies four words.

The independent decoder checks the block preambles, BMC transitions, consumer channel status, channel numbers, validity and user flags, even parity and signed 24-bit payload. Muting must produce at least half a second of zero audio in valid subframes. Each `.spdif` capture contains consecutive complete 192-frame blocks, stored as little-endian 32-bit DMA words to be shifted out MSB first. `optical.json` records the successful windows. WAV files after the first boot contain the decoded PCM.

This verifies the captured digital windows. Optical power, actual receiver lock and physical signal timing require a board and an external receiver.

## Exercising the controls

The virtual hardware responds to the production input handlers. The bench sets the volume to 36 over Wi-Fi. On Luxe it holds GPIO19 low for 180 ms. On MnCast it rotates the encoder one detent by driving B19 then A32 low and releasing them in the same order. It sends a second VOL+ using the Squeezebox NEC code. Proto has no dedicated volume keys, so the bench uses HTTP to change the level to 38, mute it and restore it. A click on Luxe GPIO12 or Proto or MnCast GPIO0 must stop streaming. A second click must make a new HTTP request and bring the sound back.

For Proto, check that the amplifier is disabled at volume zero and during pause. It must return when the test tone resumes. A long press on GPIO0 must select the saved AAC station. The bench then picks the first MP3 preset over HTTP. The two I²S slots establish the digital signal supplied to the amplifier. They cannot establish its analogue output level.

Use `bench mangacast-wrover metadata --radio-only --icy` to check the station label and the two lines reserved for track text independently of LMS. The OLED snapshot in `icy.png` shows the title `B64 - Stereo test` and the saved station `Lab` in separate areas.

## Testing two players together

Use the Linux variables above and a fresh output directory for each run. This paired test requires the Luxe and MnCast images. Luxe normally hosts. Use `--reverse` to have MnCast host and `--aac` to test 48 kHz instead of 44.1 kHz. The single-player `--guest` test also accepts Muse Proto.

```bash
pair() {
    local test="$1"
    shift
    unshare -Urn "$PY" -Bu wrover/lab/tandem.py --lab "$LAB" \
      --images "$BUILD" --output "$OUT/pair-$test" "$@"
}
pair luxe-mp3
pair mncast-mp3 --reverse
pair luxe-aac --aac
pair mncast-aac --reverse --aac
```

Each player starts on a different tone. The host can fetch 997 Hz MP3 or 1370 Hz AAC. The other player can fetch only its 1543 Hz MP3. The test scans, selects a discovered player, starts sharing and checks both I²S outputs for the host's tone. After Stop, the guest must return to 1543 Hz. Look for exit status 0 and `PASS sharing stopped`. The output contains `group.json`, captures and separate guest directories with image digests and emulator logs.

ESP-EMU assigns fixed addresses, so the two TAPs use distinct private subnets. The harness relays the actual MR60 discovery and invitation packets and the TCP byte stream between these interfaces. The source board runs the embedded Sendspin server. The harness paces the two emulators to limit virtual clock drift. The test covers discovery, protocol negotiation, memory allocation, delivery and release. It does not measure acoustic synchronisation, real Wi-Fi multicast behaviour or jitter tolerance.

## Reading results

Look for the final `PASS <board> isolated ESP32 bench` line and exit status 0. Each run prints the input image SHA-256. WAV files contain short clips captured from **the guest's I²S data pin 26**. Each check requires at least one continuous second of the expected tone on both slots. Different frequencies distinguish the current source from stale output.

| Source | Test tone | Sample rate |
|---|---:|---:|
| Radio MP3 | 997 Hz | 44.1 kHz |
| Radio AAC | 1370 Hz | 48 kHz |
| LMS MP3 | 1543 Hz | 44.1 kHz |
| Sendspin | 1770 Hz | 48 kHz |
| AirPlay | 830 Hz | 44.1 kHz |

`system.json` and `final.json` are snapshots of the virtual guest. `uart.log` omits serial RPC response packets. `emulator.log` records emulator diagnostics. MnCast PNG files reconstruct I²C display traffic at 4× magnification. Keep the output directory outside version control.

Digital data, bus writes and simulated controls cannot establish speaker quality, analogue gain, battery accuracy, bus timing on a physical PCB or long-term Wi-Fi stability. These tests use no external music or live service accounts.

## MnCast audio during an update check

Run the host arbitration test from the edition directory.

```bash
g++ -std=c++20 -O1 -pthread -fsanitize=address,undefined -no-pie \
  wrover/lab/test_mncast_https.cpp -o /tmp/mn-https
/tmp/mn-https
```

For the ESP-EMU regression, use an isolated workspace with the [OTA lab](../ota/README.md) TLS fixture, a public verification key and a matching signed `mangacast-wrover.ota` for the same version. The bench needs no signing key. Keep all test builds off physical hardware.

1. Generate the disposable TLS files with `python -B wrover/lab/github_server.py --generate <tls>`. Build with `python -B wrover/lab/voice.py <build> --version 67 --public <public.der> --fixture <tls>/ca.pem`. Only this staged test player maps the AAC station and its metadata to local servers. It polls metadata once per second after each completed request.
2. In a separate temporary directory, take a **copy** of a clean 4 MiB MnCast B67 image with blank settings, Recovery at `0x10000` and the player at `0xc0000`. Keep the boot selector and replace only the player in the copy. Never use a dump of a user's device.
3. In the Linux test environment, set `ROOT` to the lab directory. Put the clean image in `clean.bin`, use the build folder `build`, and place the TLS files and signed manifest in `tls` and `assets` respectively.

```bash
python - "$ROOT" <<'PY'
from pathlib import Path
import sys
root = Path(sys.argv[1])
raw = (root/'clean.bin').read_bytes()
app = (root/'build/build/wrover_lab/firmware.bin').read_bytes()
assert len(raw) == 0x400000 and raw[0x9000:0xd000] == bytes([255])*0x4000
assert len(app) <= 0x340000 and b'https://10.89.0.1:8443/livemeta/pull/' in app
with (root/'emu-only.bin').open('xb') as f:
    f.write(raw[:0xc0000] + app.ljust(0x340000,bytes([255])))
PY
unshare -Urn "$HOME/muse-test33/bin/python" -Bu wrover/lab/smoke.py \
  --board mangacast-wrover --image "$ROOT/emu-only.bin" --radio-only \
  --ota-audio "$ROOT/tls" "$ROOT/assets" 6 --output "$ROOT/trial1"
```

The first check sets the simulated clock. Subsequent checks deliberately start with a pending metadata response. The lab alternates HTTP and serial requests and verifies that the TLS socket for the manifest opens only after the metadata response is released. It checks the signed manifest through a redirect, reads the decoded 48 kHz signal, checks artist and title and compares DMA and short-write counters. The final cases exercise HTTP rejection, an invalid manifest and a successful retry. For a longer run use 16 checks and `--ota-spacing 16` (host seconds).

This isolates competition between HTTPS clients. The network has no route to GitHub or FIP. Hardware acceptance still requires live FIP, the actual release service, and recording the device counters and uptime across checks.
