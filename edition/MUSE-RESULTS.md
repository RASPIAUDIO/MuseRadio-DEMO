# Muse Radio S3 · local qualification

[Setup and rollback](MUSE-SQUEEZELITE.md) · [Linked component sizes](docs/muse-edition/components.csv) · [Hardware samples](docs/muse-edition/measurements.csv)

## Beta 22 · Station names, artwork and RFI

**Release image** · 4,150,432 bytes, with 43,872 bytes free in app0. SHA-256 `fcd6f280eafb9f99d3f7162c644f5cc1b7f2e223d2699dbb6d67c10c37a1303a`.

| Check | Result |
| --- | --- |
| Release binary in esp-emu | Updated the retired RFI preset and preserved a custom URL. Lab FM kept its name and received the track and artist. The first logo request returned HTTP 404. The retry succeeded and the player sent the image to the display. |
| Live LMS fixture in esp-emu | Received the station name independently of title and artist. After a 404 for the default thumbnail, the player loaded artwork from the LMS plugin path. |
| Host tests | Passed source handover, microphone rate conversion, volume, USB range, EQ and all 43 LMS browser redraw comparisons. Chrome passed the desktop and mobile settings checks. |
| Muse Radio S3 test build | The app passed flash readback. Direct RFI decoded MP3 at 44.1 kHz. FIP decoded AAC at 48 kHz and sent covers to the display across track changes. The final direct RFI and FIP check showed zero buffer events and zero short writes. |

**Scope** · The hardware tests used the development build. Only the version identifiers changed for the release rebuild. Device counters and emulator output were checked. Listening and physical screen inspection remain unconfirmed.

**LMS network caveat** · The local Lyrion 9.0.3 server failed two DNS lookups for the RFI host. A temporary IP test played the same MP3 stream through LMS for 16 seconds and returned to FIP. The direct radio resolved the hostname successfully. Keep the hostname in favorites because streaming IPs may change.

## Beta 21 · LMS browser and audio regression tests

**Muse Radio S3 · esp-emu · Lyrion Music Server 9.0.3**

Application size 4,145,312 bytes. Space left in the 4 MiB app partition 48,992 bytes.

Application SHA-256 `0b716d753825525bb02a7d3e92647c7264307c7171d9af9c30ef9dca54e95d68`

### Front panel

- The final image passed a simulated front-panel run using an isolated SlimProto and JSON-RPC endpoint. CHECK skipped Squeezelite offline. With a connection, the knob opened the browser, traversed artists, albums and tracks and requested the second song. The first Back press after the playback notice returned to the album list.
- Disconnecting with a menu open closed it. Key 3 then recalled the local FIP preset. The page became available on reconnection without rebooting.
- A separate run during integration used a live LMS library with the emulated radio. It exercised the empty Favorites view, Radio, Artists, Albums, Playlists, the second page of albums, MP3 selection, pause, resume, the inactivity timeout and a network interruption. Listing a third-party service does not guarantee playback from it. One Deezer selection did not deliver audio. The local test MP3 played successfully.
- The host renderer matched a clean redraw in 43 list navigation states. This checks pixel placement and scroll gutters, not physical SPI timing, sound quality or button feel.

- The headless Chrome checks passed for the r35 preset editor, System, saving and reading LMS settings, and the desktop and mobile Advanced layouts with simulated data.

### Playback through LMS

Each source contains 11 seconds of stereo audio with 997 Hz on the left and 1543 Hz on the right. All files reached the stopped state. The PCM comparison counts stereo frames that differ from the decoded reference, including missing frames at the end. A dash means no sample comparison was made.

| Input | Decoder | I²S Hz | Signal (s) | Underruns | Different frames |
| --- | --- | ---: | ---: | ---: | ---: |
| WAV 16-bit | PCM | 48000 | 11.000 | 0 | 0 |
| AIFF 16-bit | PCM | 44100 | 11.000 | 0 | 0 |
| MP3 CBR 192 kb/s | MP3 | 44100 | 11.000 | 0 | — |
| MP3 VBR | MP3 | 48000 | 11.000 | 0 | — |
| AAC ADTS | AAC | 44100 | 11.000 | 0 | — |
| AAC in M4A | FLAC | 44100 | 11.000 | 0 | — |
| ALAC 24-bit | ALAC | 96000 | 11.000 | 0 | 0 |
| Ogg Vorbis | Vorbis | 44100 | 10.996 | 0 | — |
| Ogg Opus | Opus | 48000 | 11.006 | 0 | — |
| FLAC 24-bit | FLAC | 96000 | 11.000 | 0 | 0 |
| Ogg FLAC | FLAC | 48000 | 11.000 | 0 | 0 |
| AIFF 24-bit | PCM | 96000 | 11.000 | 0 | 0 |
| WAV 24-bit | PCM | 96000 | 11.000 | 0 | 0 |

LMS sent both MP3 files natively. This server converted AAC in M4A to FLAC. Direct M4A decoding was tested separately. The independent 20-case SlimProto suite also passed, including raw PCM, direct WAV/AIFF, VBR, ALAC up to 96 kHz, Ogg FLAC and transport controls.

Reproduce the firmware tests from the source checkout using `tools/bench-muse-browser.py` and `tools/bench-muse-edition.py` in isolated network namespaces. See `tools/lms-view-sim/README.md` for the rendering checks. Physical radio, USB audio, IR remote and third-party online playback remain bench checks.

## Beta 20 · PCM end of stream

Lyrion Music Server 9.0.3 on Windows served 11-second stereo files to the actual Muse Radio S3 application running in esp-emu. Durations below measure the signal on digital I²S, rounded to milliseconds. The left and right tones were 997 and 1543 Hz throughout the test set. No physical listening test or hardware flash was performed.

| Source | LMS stream | I²S (Hz) | Signal (s) | Reported underruns |
| --- | --- | ---: | ---: | ---: |
| WAV 16-bit | PCM | 48000 | 11.000 | 0 |
| AIFF 16-bit | PCM | 44100 | 11.000 | 0 |
| MP3 CBR 192 kb/s | MP3 | 44100 | 11.000 | 0 |
| MP3 VBR | MP3 | 48000 | 11.000 | 0 |
| AAC ADTS | AAC | 44100 | 11.000 | 0 |
| AAC M4A | FLAC (LMS conversion) | 44100 | 11.000 | 0 |
| ALAC 24-bit | ALAC | 96000 | 11.000 | 0 |
| Ogg Vorbis | Vorbis | 44100 | 10.996 | 0 |
| Ogg Opus | Opus | 48000 | 11.006 | 0 |
| FLAC 24-bit | FLAC | 96000 | 11.000 | 0 |
| Ogg FLAC 24-bit | Ogg FLAC | 48000 | 11.000 | 0 |
| WAV 24-bit | PCM | 96000 | 11.000 | 0 |
| AIFF 24-bit | PCM | 96000 | 11.000 | 0 |

The published Beta 19 binary reproduced both short endings with the same LMS server. WAV stopped at 10.239 s and AIFF at 8.916 s. Their 102-byte and 78-byte headers both left two bytes of a four-byte frame at the 384 KiB ring boundary. After the HTTP connection closed, the old decoder checked only the contiguous part of the buffer. Beta 20 checks the total unread data and rebuilds the split frame before draining the rest.

For both 16-bit tracks, all 528,000 WAV frames and 485,100 AIFF frames matched the source on both channels. A clean emulator restart with reversed playback order gave the same result. Both 24-bit files at 96 kHz matched all 1,056,000 frames per file. The FLAC, ALAC and Ogg FLAC outputs also matched their decoded sources frame for frame. Constant and variable bitrate MP3 played directly. LMS transcoded AAC in M4A to FLAC in this setup.

All 20 direct SlimProto tests listed in the Beta 19 section passed again with Beta 20. The previous five-second PCM test could pass a truncated signal. The new duration check rejects the old WAV and AIFF captures and requires the complete frame count on the new ones. To repeat the focused tests in the WSL emulator lab, run

```sh
PY=/mnt/d/muse-s3-emulation/net-venv/bin/python
unshare -Urn "$PY" tools/bench-muse-edition.py --codec wav --rate 48000 --seconds 11
unshare -Urn "$PY" tools/bench-muse-edition.py --codec aiff --rate 44100 --seconds 11
```

Application SHA-256 `b5a6e26a5517ad886c4c8238b3048de27be65d37c130d243a1f02fdf1e22d86c`, 4,125,456 bytes in app0, 68,848 bytes free.

## Lyrion 9.0.3 integration test

A real Lyrion Music Server sent 11-second stereo files to the Beta 19 application in the ESP32-S3 emulator. Each signal had 997 Hz on the left and 1543 Hz on the right. We checked the format requested by LMS and measured both channels on the emulated digital output. No physical Beta 19 playback has been verified.

| File | Format sent by LMS | Output rate | Signal duration |
| --- | --- | ---: | ---: |
| MP3, 192 kb/s | MP3 | 44.1 kHz | 11.000 s |
| MP3, VBR | MP3 | 48 kHz | 11.000 s |
| AAC, ADTS | AAC | 44.1 kHz | 11.000 s |
| AAC, M4A | FLAC (server conversion) | 44.1 kHz | 11.000 s |
| ALAC, M4A | ALAC | 96 kHz | 11.000 s |
| Ogg Vorbis | Vorbis | 44.1 kHz | 10.996 s |
| Ogg Opus | Opus | 48 kHz | 11.006 s |
| FLAC | FLAC | 96 kHz | 11.000 s |
| Ogg FLAC | Ogg FLAC | 48 kHz | 11.000 s |
| WAV | PCM | 48 kHz | **10.239 s** |
| AIFF | PCM | 44.1 kHz | **8.916 s** |

The WAV and AIFF results repeated after restarting the emulator and reversing the order. The 192 kb/s MP3 played in full both times. On the physical Beta 18 radio, LMS stopped before sending that same MP3 because it could not find a playback rule. The shorter synthetic tests below do not cover the early endings.

## Beta 19 · Native LMS streams on the emulated Muse Radio S3

The beta 18 application reported `ogf,flc,aif,pcm` in SlimProto HELO. Beta 19 reports `ogf,flc,wav,aif,pcm,mp3,aac,alc,ogg,ops`. The client now accepts MP3 directly. No change to the standalone station list or Wi-Fi radio decoder.

Application SHA-256 `d90ced3260de770cae299e64d88f51b07ffb584af43367150115377650595e53`, 4,128,224 bytes in app0, 66,080 bytes free. The local update uses the existing 8 MiB board layout.

| Encoded stream sent to the player | Verified stereo I²S rates | Test details |
| --- | --- | --- |
| MP3 | 44.1 and 48 kHz | 192 kb/s CBR, plus VBR with ID3 at 44.1 kHz |
| AAC-LC | 44.1 kHz | ADTS and fast-start M4A, 160 kb/s |
| Vorbis | 44.1 kHz | Ogg container |
| Opus | 48 kHz | Ogg container, 128 kb/s |
| ALAC | 44.1, 48, 88.2 and 96 kHz | Fast-start M4A, 24-bit at 48, 88.2 and 96 kHz |
| FLAC | 96 kHz | 24-bit |
| Ogg FLAC, WAV and AIFF | 44.1 and 96 kHz | 16 and 24-bit respectively |
| Raw PCM | 48 kHz | 16-bit |

All 20 runs used the packaged ESP32-S3 application in esp-emu with a simulated SlimProto server. HTTP supplied the encoded bytes directly. Each run checked HELO, stream start and end, the I²S rate and separate 997 Hz left and 1543 Hz right tones. All 24-bit runs measured 256 distinct values in bits 17–24 on both channels. The MP3 control run also checked pause, mute, resume, return to the previous source, reconnection and gain against an independently decoded reference. The longer MP3 sample ran for 20 seconds.

These are short digital checks. A physical radio with a real LMS library, long playback, seeking and gapless transitions still need testing. For M4A files with the index at the end, use server-side conversion if direct playback fails.

Reproduce the MP3 checks in the WSL emulator lab described in [the guide](MUSE-SQUEEZELITE.md).

```bash
PY=/mnt/d/muse-s3-emulation/net-venv/bin/python
unshare -Urn "$PY" tools/bench-muse-edition.py --codec mp3 --exercise --seconds 7
unshare -Urn "$PY" tools/bench-muse-edition.py --codec mp3 --mp3-vbr
unshare -Urn "$PY" tools/bench-muse-edition.py --codec mp3 --rate 48000 --seconds 20
```

## Beta 18 · 17 December 2026 · Direct FIP playback

[Bench samples](docs/muse-edition/fip-dma.csv) from the physical Muse Radio S3 on FIP preset 3, 35% volume, AAC at 48 kHz. Beta 17 added I²S transmit queue overflow measurement to the previous radio scheduling. Beta 18 moves the radio decoder from core 0 to core 1, raises its priority from 2 to 6 and caps each web stream read at 2 KiB. No change to the stream format, DMA size or station URL.

| Measured while playing | Beta 17 | Beta 18 |
| --- | ---: | ---: |
| Active observation span | 205.6 s | 303.8 s |
| Write intervals with missed DMA buffers | 18 | 0 |
| Missed DMA buffers (4 ms per block) | 34 | 0 |
| Longest interval between writes | 46 ms | 26 ms |
| Short writes | 0 | 0 |

Counters include the initial fill. Beta 17 missed 21 blocks during startup and 13 later. Several later events clustered about 27 seconds apart as the input ring filled. The corrected run included title changes and an artwork transfer. The two live broadcasts had different input buffer occupancy. This combined test cannot isolate each change or prove long-term acoustic continuity. No microphone recording was made.

The application-only flash was verified on the device. Image size 4,038,592 bytes, SHA-256 `08f65dfcfcf614e149775bd6d5dcdd58239dc09c0c1994c4c3fcbf2fc03e7486`.

## Beta 16 · 17 December 2026 · Larger artwork and a clear pause button

The artwork and source tile grew from 88 × 88 to 120 × 120 pixels. The elapsed time used to erase the top of the pause icon. The timer, transport button and artwork now have separate drawing areas.

| USB audio | LMS playback |
| --- | --- |
| ![USB with the full pause icon](docs/muse-edition/usb-beta16.png) | ![LMS with the larger artwork](docs/muse-edition/artwork-beta16.png) |

These are emulator captures, with the device name scrolling on the USB screen. The 35 × 35 pause region is pixel-identical in both captures. The emulator fetched 120 × 120 artwork from the test LMS server. A separate 24-bit FLAC test at 44.1 kHz confirmed 997 Hz on the left and 1543 Hz on the right, with all 256 low-byte values present on each channel.

On the physical Muse Radio, FIP (48 kHz AAC) switched to USB (44.1 kHz PCM) and back at 35% volume. The firmware reported artwork sent to the display on FIP, cleared it on USB and restored it on return, with zero short writes and underruns. Visual confirmation on the physical panel is pending.

The application-only update preserved settings. The 4,036,944-byte image leaves 157,360 bytes in app0. Flash verification passed and the running firmware reported `2.0-squeezelite-beta16`. SHA-256 `829530dcd7e97d773ec148c4bee25277c39b8e7d98c4c07bd1ded476ec1993b3`.

## Beta 15 · 17 December 2026 · USB controls and artwork

The 4,034,144-byte S3 application leaves 160,160 bytes in app0. The bootloader readback matched SHA-256 `47d4215d47d141532f40d93e176174376379e647d63dc482505f0fd7e2635f2f`. The running application reported `2.0-squeezelite-beta15` over the USB serial interface. Only the application partition was updated.

### USB playback, microphone and settings

Windows enumerated a new adaptive speaker, a microphone and the serial interface. The old Windows profile cached the former 1 dB volume range. The new USB revision and serial suffix gave the master control its own endpoint settings, with 0.125 dB resolution. No companion app is installed or needed.

- During simultaneous WASAPI playback and capture, 403,074 speaker frames and 435,360 microphone frames passed through the test callbacks. 327 microphone blocks contained a nonzero signal. No recording was saved. No host audio errors, short writes or USB underruns were observed.
- Seven checks passed. The PC set 32. The encoder path stepped to 31 and back to 32. Mute and unmute worked from both sides. All four device notifications completed. System, setup and presets were read over the same USB connection. The real computer and radio were used with serial commands exercising the encoder and button handlers. Physical detents and contacts still need a hand check.
- With LMS playing at 35, Windows moved to 12. LMS stayed at 35. USB resumed at 12 and was set back to 35. Host tests verified all 101 values, including zero. The low-volume sweep on the preceding USB build also verified 0, 1, 2, 3, 5 and 10 on the Windows endpoint.
- System and Advanced loaded over Wi-Fi in headless Chrome at 390 and 1200 pixels. The Wi-Fi editor stayed restricted to the captive portal and USB.

### Physical Muse test matrix

| Input | Data observed on the radio | Handover |
| --- | --- | --- |
| AirPlay 1 | PCM 44.1 kHz, Muse Air, Radio Test, PNG | USB resumed with the correct device name |
| AirPlay 2 | PCM 44.1 kHz, Muse Air, Radio Test, PNG | USB resumed |
| Sendspin | PCM 48 kHz, Muse Spin, Radio Test, artwork and metadata roles on a local test server | USB resumed |
| LMS | FLAC 44.1 kHz, Stereo check, RaspiAudio Lab, LMS JPEG | USB resumed after the 12-second file |
| FIP preset 3 | AAC 48 kHz, Seratina, artist list and Radio France image | CHECK command returned to USB |

Each row produced a nonempty title, an artist, decoded pixels and a completed TFT push call. The USB return cleared both picture flags. This verifies the firmware display path. Panel appearance and listening quality were not assessed by a person during this run. The two AirPlay modes were tested separately with one deliberate restart to switch versions. The initial PNG crash in beta 13 was reproduced twice. Moving the fallback decoder to a dedicated PSRAM stack and keeping PNG out of the ROM JPEG path resolved the reproducer on beta 14 and beta 15.

FIP can take several seconds after first boot to synchronize time and retrieve artwork. Other stations depend on ICY data and supported same-origin logos. USB audio exposes signal information only. Spotify playback and artwork remain unverified. These short tests do not certify multiroom clock accuracy or long-term stability. AirPlay 2, Sendspin and automatic LMS discovery were restored after testing.

## Beta 10 · 17 December 2026 · Volume

The 3,930,992-byte image leaves 263,312 bytes in app0. Flash readback and the running USB identity both passed. SHA-256 `cda62c6ecf739289c0e098d75b7d9a3592221becccef7a982a56f8b84a3f55fa`.

| Check | Result |
|---|---|
| Identical FLAC 24/48 input at LMS 50 in esp-emu | I²S peak/input peak was 0.05859375 on beta 9 and 1.0 on beta 10, both channels. The ES8388 now handles the common volume. |
| FLAC 24/96 in esp-emu | Both peaks at 1.0, all 256 lower-byte values present, pause, mute, disconnect and source restore passed |
| Physical Muse, USB 44.1 kHz at 90 | AirPlay 2, Sendspin and LMS each returned to USB at 90. No additional buffer alerts or short writes observed. |
| Controller comparison | AirPlay 2, Sendspin and LMS each reported an output setting of 33 for the same requested level. Restored Sendspin to 100 and LMS to 50. |
| Real Lyrion, FLAC 24/48 | Idle volume commands left USB unchanged. A request for 100 started at 90. Tested mute and restore, 1, 12, 25, 33, 40, 42, 44, 47 and 50. |
| Host tests | All 100 mixer levels, stereo balance, 10,201 handover combinations, EQ, loudness, mic conversion and nested source transitions passed. |
| Status | System page and level accessible via Wi-Fi and USB. Advanced page is Wi-Fi only. |

These measurements cover digital signals and firmware commands to the codec. They do not measure analog output or perceived loudness. The endurance results below apply to beta 9.

## Beta 9 · 16–17 December 2026

| Application | Bytes | Free in the 4 MiB slot | LMS |
|---|---:|---:|---|
| Published r35 | 3,690,800 | 503,504 | No |
| Squeezelite Edition beta 9 | 3,932,848 | 261,456 | Yes |

The installed application was verified against SHA-256 `b6bb2986efc47022fc04a0d8adc51b041d576ec0424fddf31d77c75aac759b01`. The update used only app0 at `0x400000`. The virtual ROM update also preserved every byte outside the update sectors. Static RAM use from the build report was 118,972 bytes.

A clean build from the source ZIP succeeded in a separate directory. Its 3,934,720-byte application differs by 1,872 bytes from the image tested on the Muse. The generated SDK settings and partition table matched. This confirms buildability. Bit-for-bit reproducibility remains unproven. The installer uses the verified hardware image above and the original r35 application. The r35 and S31 profiles also compiled separately. All six profiles passed chip ID, checksum and layout checks.

### Physical Muse, 24-bit stereo FLAC via LMS

| Rate | Samples | CPU 0 median | CPU 1 median | Minimum free internal RAM | Minimum free PSRAM | LMS underruns / short writes |
|---|---:|---:|---:|---:|---:|---:|
| 44.1 kHz | 14 | 21.5% | 20.5% | 54,791 B | 3,070,040 B | 0 / 0 |
| 48 kHz | 14 | 38% | 27% | 54,947 B | 3,061,808 B | 0 / 0 |
| 96 kHz | 14 | 41% | 27% | 54,319 B | 3,052,140 B | 0 / 0 |

15-second test files with 997 Hz on the left and 1,543 Hz on the right. Samples exclude the first second and final half-second. Load is estimated by counting non-idle ticks per core. The first run included pause, stationary elapsed time and resume. Each run ended on the local source and microphone blocks kept advancing. These results cover the player and digital output counters.

### Source changes and USB

| Check | Observation |
|---|---|
| USB → LMS → USB | PC playback recovered, LMS stopped |
| USB → LMS → Sendspin → USB | Paired test server, timed stereo FLAC 24/48, clock locked, LMS stopped |
| USB → LMS → AirPlay 2 → USB | 815 packets decoded, 614 playback blocks, no reported drops, underruns or late packets |
| Simultaneous native USB | Speaker at 44.1 kHz, host mic input at 48 kHz, active mic blocks and serial System, Wi-Fi and preset requests. No WASAPI errors during the run. No microphone recording saved |
| Reconnect stress | 40 settings opens and five Improv device-info reads passed on the physical port. Chrome replayed real serial replies through two reconnects |
| Wi-Fi web interface | System and Advanced opened in headless Chrome. Wi-Fi setup restricted to USB or the captive portal |
| Isolated firmware emulation | PCM and FLAC 24-bit stereo at 44.1, 48, 88.2 and 96 kHz. Both FFT peaks and 256 distinct low-byte values in the 24-bit signal at each rate. Boot without LMS, pause, disconnect, reconnect and NVS readback passed |

The USB speaker counter increased once per Windows stream closure, twice in total across the beta 9 tests. It was stable during the measured playback intervals. Short mic reads were logged around transitions. No claim is made about glitch-free analog audio or microphone continuity through all transitions.

### Endurance

The eight-hour test started at 23:54 CET on 16 December, using a local stereo 24-bit / 48 kHz FLAC streamed by Lyrion over Wi-Fi. Two low-amplitude tones keep the speakers quiet. This exercises the decoder, output, network session and metadata polling at a low compressed data rate. It does not saturate the network or measure acoustic output. Telemetry is sampled every 10 seconds, with no microphone recording.

**8 h 00 min 02 s completed.** The player resumed 48 kHz AAC radio automatically after the host stopped the test track. The web and USB interfaces both responded afterwards. The player was set back to LMS auto-discovery for the next boot.

| Metric | Observation |
|---|---|
| Playback | No resets, LMS underruns or short output writes recorded |
| CPU 0 / CPU 1 | Median 29% / 17%, maximum 33% / 32% |
| Internal RAM | Median 55,095 B free, minimum 53,919 B, unchanged median between the reference and final windows |
| PSRAM | Median 3,104,392 B free, minimum 3,086,628 B, median change −16 B |
| HTTP diagnostics | 2,878 valid replies from 2,881 attempts. Median response 156 ms |
| Timing | Player elapsed counter advanced 28,803.189 s in 28,802.21 s of wall time, about 34 ppm ahead |

The strict monitor flagged three HTTP timeouts for review and exited with a nonzero status after the full duration. At 1:36:40 one sample was missed. Playback advanced 19.962 s across a 19.977 s gap. At 7:18:42 two adjacent requests timed out. Playback advanced 29.931 s across 29.961 s. On both sides of each gap, the device uptime advanced and both error counters remained at zero. There was no progressive memory loss visible in the samples. A telemetry-only test cannot exclude every audible glitch.

[All samples including timeouts](docs/muse-edition/endurance.csv) · [Monitor summary](docs/muse-edition/endurance.json)

The internal and external memory changes compare the median over minutes 5–15 with the final ten minutes. CPU and memory describe this particular stream and the enabled network services.

## Scope

One 8 MiB / 8 MiB ESP32-S3 Muse Radio with ES8388, Wi-Fi and USB, Windows, Lyrion Music Server 9.0.3. The pre-test readback of the application matched the published r35 binary. The original 8 MiB backup was verified against the device and is kept out of the web directory and update kit.

The initial 16-bit image fit in 3,929,040 bytes. Its emulator output passed separate left and right frequency checks at 44.1 and 48 kHz. The current build uses Q31 stereo samples, 32-bit I²S slots and a 24-bit converter input. r35 uses the original Muse audio path. The board limits this test to 96 kHz. The [ES8388 data sheet](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1141/ES8388.pdf) specifies a double-speed sampling range up to 100 kHz. No 192 kHz playback or analog dynamic range is claimed.

## Controls and audio

- Host tests ran 100 iterations per source combination, including USB and radio, LMS interruption by AirPlay or Sendspin, local recovery and stale session teardown. These are control tests, separate from the short hardware runs.
- The ten EQ centers and loudness were checked at 44.1, 48, 88.2 and 96 kHz. The mic adapter preserved a 440 Hz tone across six input rates. Volume checks covered 100 steps, mute, limits and conversion from 31 legacy steps.
- On the physical board, beta 9 started legacy AirPlay on five consecutive boots. It reported 44.1 kHz PCM and timing lock with zero queue drops during the test, then resumed a 48 kHz AAC station. AirPlay 2 was re-enabled afterwards.
- The LMS 120 × 120 JPEG and track data reached the display code. A second cover returned as PNG did not decode in that test. Pressing CHECK was exercised via its serial command. Screen appearance, physical button contacts, rotary controls and analog output need a hands-on check.
- Chrome tested both page sizes and the r35 preset editor. The advanced view is a Muse-specific settings page. Hardware and NVS are read-only diagnostics and the console shows recent status changes. There is no unrestricted NVS editor.
- Spotify Connect includes the playback state changes from upstream. A listening session with an account and a successful audio-key exchange remain unverified.

## Build choices

The Muse keeps its station decoders, Sendspin's micro-FLAC and LMS libFLAC. Each owns a different streaming or timing interface. Replacing them with one backend would change the standalone radio and interrupt the baseline comparison. The map attributes their sizes separately. The S31 and the three WROVER builds share no new Muse-only runtime code.
