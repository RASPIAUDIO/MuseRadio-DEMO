# Muse Radio S3 · Squeezelite Edition

**Local beta for an 8 MiB Muse Radio with the r35 partition layout.** Use it as a standalone internet radio or select it as a player in Lyrion Music Server (LMS). The receiver shares the r35 display, ES8388, amplifier, microphone, volume control and equalizer.

[Measurements and coverage](MUSE-RESULTS.md) · [Component sizes](docs/muse-edition/components.csv)

## Local update kit

The ZIP includes two application images, the local installer and the USB settings client. It is intended for a Muse Radio S3 already using the r35 partition layout. The board selector cannot verify the existing layout. Do not use the kit to initialize a blank board. Keep a full backup private.

Extract the kit. From its folder run `python -m http.server 8767 --bind 127.0.0.1 --directory web` and open [USB Configurator](http://127.0.0.1:8767/SerialConfig/) in desktop Chrome. Select **Squeezelite Edition**, enter BOOT mode, then choose **Update firmware**. After a normal restart use **Open settings over USB**. The serial monitor must be closed before opening the same port. For console logs, send `help` in a serial terminal. Diagnostic text is enabled for 30 seconds. An Improv request switches back to binary replies immediately.

## From source

1. Build the application and open the [local installer](http://127.0.0.1:8767/SerialConfig/) in Chrome.

   ```powershell
   python firmware.py build muse-radio-s3-squeezelite
   python firmware.py verify muse-radio-s3-squeezelite
   python firmware.py serve --port 8767
   ```

2. Back up the entire flash before the first beta test. Install **Muse Radio S3 · Squeezelite Edition** on an existing r35 radio. Use an application-only update. Never select erase all. Keep your private flash backup outside the web server. The kit includes a clean r35 application.
3. Open **System → Squeezelite / LMS** over USB or Wi-Fi. Leave the server blank for local discovery or enter a hostname or IPv4 address. Change the player name if needed, save and restart. Select the radio in LMS.
4. Open **Advanced Squeezelite** over Wi-Fi at `http://<radio-ip>/advanced`. Player settings and the ten-band EQ use the same storage as System. Network, hardware, player NVS and playback events are diagnostic views. The console records changes during the current visit. Raw flash editing and cross-board OTA are unavailable.

## Everyday use

| Action | Expected result |
|---|---|
| Boot without LMS | Normal r35 startup, with server discovery in the background |
| Start LMS while listening to USB or a station | LMS takes over the speakers |
| Pause LMS | Silence until resume or stop |
| Stop LMS or lose the server | Return to the previous local source and reconnect in the background |
| Start AirPlay or Sendspin during LMS | AirPlay has first priority, followed by Sendspin and LMS. The previous network stream is discarded |
| Press CHECK during network playback | Leave the network stream and restore local playback |
| Press CHECK locally | Radio → USB → Squeezelite → Radio. Without a connected LMS the cycle is simply Radio ↔ USB. |
| Press 1, 2 or 3 | Recall the corresponding preset outside setup and the LMS browser |

## Beta 22 · Radio stations and artwork

The large line shows the preset name. The smaller line scrolls the title and artist. For live LMS streams the station name depends on the information supplied by the server.

FIP can fall back to the original image when a thumbnail fails. The player retries a failed radio image up to twice. A station that sends no usable artwork still shows the source icon.

The first boot replaces the exact retired RFI URL in local presets and the catalog. For favorites stored separately in LMS, use `http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3`. Check DNS on the LMS server if the station works only in direct radio mode.

## Beta 21 · Browse LMS on the radio

Connect the Muse to Wi-Fi and select it in LMS. On the radio, tap **CHECK** until **Squeezelite** appears. This page is offered when the player is connected to LMS and knows its HTTP endpoint. Turning the station knob also opens the menu during LMS playback.

| Control | While browsing |
| --- | --- |
| Turn the station knob | Scroll through items |
| Press the station knob | Open a folder, play a track or choose **Play all** |
| 1 | Go to the menu root |
| 2 | Return to Now Playing |
| 3 | Go back one level |
| CHECK | Exit the selected Squeezelite page and return to radio |

![Simulated home menu and artist list](docs/muse-edition/browser-beta21.png)

*Simulated menu area with sample artists. The radio keeps the Wi-Fi and battery icons above this area.*

The root contains Now Playing, Favorites, Radio, Artists, Albums and Playlists. In Now Playing, press the station knob to pause or resume an active LMS stream. After 30 seconds without input the menu closes. If the player disconnects from LMS, the menu closes and the station controls return to local use. An incoming LMS stream can still interrupt a local source without visiting this page.

Adapted from [maito78’s Muse Radio LMS browser](https://github.com/maito78/MuseRadio-DEMO/commit/9a1af6b9ed847c6e911a90ed63d77d04bdb42219).

## Volume on the Squeezelite Edition

**System → Audio diagnostics → Source** shows the output level requested from the ES8388, from 0 to 100. The knob, USB, radio, AirPlay 2, Sendspin and LMS use the same scale. Each step from 1 through 94 changes gain by 0.5 dB. The last six steps change it by 1.5 dB each. Zero mutes playback.

When AirPlay 2, Sendspin or LMS interrupts a local source, playback starts at the lower of the local and incoming levels. If the sender's slider starts above the local level, bring it down to the displayed level to take control, or use the knob. This also applies after muting. Stop the stream to restore the previous local level. A temporary network level does not replace the saved startup volume.

The LMS adapter maps the SqueezePlay volume curve to the hardware scale. Only the relative left/right balance remains in the PCM mixer, alongside track gain and fades. A server with fixed output leaves the initial level under local control. Identical volume settings do not normalize differences in recording loudness.

### One USB playback volume

When the Muse is the active USB speaker, the computer's device volume and mute follow the encoder and mute button. Host changes use the same path in reverse. The microphone level and application-specific mixers stay independent. No desktop service is required. After a firmware upgrade Windows may register a new **Muse Radio** playback device, microphone and COM port. Select the active entries. The initial playback setting for the new profile is 35/100 until the host supplies a level.

The USB Audio 2.0 master control reports −50 to 0 dB in ⅛ dB steps. The mapping targets Windows' endpoint slider. Other operating systems can apply a different scale. An adaptive stereo OUT endpoint frees an IN endpoint for change notifications while keeping the microphone and the USB settings interface available.

## Now playing

| Source | Display when available | When information is missing |
| --- | --- | --- |
| AirPlay 1 and 2 | Sender title, artist, artwork and playback time | Receiver name and source icon |
| Sendspin | Music Assistant metadata, negotiated JPEG artwork, position or LIVE | Source icon |
| LMS | Current title, artist, cover, elapsed time or LIVE | Squeezelite name or source icon if the LMS web service is unavailable |
| Internet radio | ICY stream title, same-origin station logo, LIVE. The built-in FIP stream also uses Radio France live metadata and artwork | Station name |
| Spotify | cspot metadata and artwork when supplied by the service | Service availability depends on Spotify authentication and playback |
| USB audio | Device name, PCM rate and stereo signal, or waiting status | Standard USB audio does not carry the title or cover from the PC |

The 120 × 120 artwork area accepts baseline JPEG, progressive JPEG and PNG within memory and transport limits. Large or unsupported images fall back to the source icon. The FIP lookup uses HTTPS and requires a valid device clock. It does not send listening history or track titles to a search service. The audio diagnostics API reports the active source's title and artist when supplied and a `cover` flag for the decoded image and a `cover_sent` flag when the TFT transfer has been issued. The latter cannot confirm what the panel looks like.

**Radio dropout diagnostics.** Check *Radio DMA gaps* in System or on the radio info screen. During direct Internet radio playback the counter advances when the I²S driver has recycled an output buffer before the writer could refill it. The counts accumulate since boot. Compare them before and after a listening interval. The first write after a station starts establishes a fresh baseline.

In `/api/system`, `audio.buffer_events` reports affected write intervals, `radio_missing_buffers` counts skipped blocks (192 frames per block, 4 ms at 48 kHz), `radio_buffer_bytes` samples the compressed stream reserve and `radio_max_interval_ms` tracks the longest observed interval between writes. A successful write can arrive late even if `short_writes` stays at zero. These counters do not detect silence already encoded in a broadcast or a fault downstream of I²S.

The cover and source icon share the right column. The title scrolls within the left column. The timer, transport button and temporary volume indicator have separate refresh areas so the clock can disappear without erasing any part of the button.

### Reproduce a handover on the bench

1. Play a quiet stereo file to **Muse Radio** over USB. Open the microphone and the USB settings page at the same time. Move the Windows device slider, turn the encoder one detent in each direction and toggle mute on each side.
2. While the USB stream is open, play a tagged track with a small cover over AirPlay, Sendspin or LMS. Watch `/api/system` on the radio. In `audio`, look for the new source, nonzero output rate, title, artist, `cover` and `cover_sent`.
3. Change the PC volume while the network track is playing. The network level should remain unchanged. Stop the sender and verify the updated USB level, the device name and the absence of the old artwork.
4. Choose the FIP preset. Wait for network time and the station feed. Check the title, artist, image and LIVE label. Press the check button to return to USB.
5. For repeatability the serial console accepts `volume +`, `volume -`, `volume mute`, `preset 1` through `preset 3` and `source toggle`. Close the configurator before using the same port for console commands. These commands exercise the input handlers and do not test physical contacts.

## Native LMS playback in beta 20

The [MP3 report](https://forum.raspiaudio.com/t/muse-radio-squeezelite/1099/63) concerns playback from Lyrion. Beta 18 announced only `ogf,flc,aif,pcm` to the server. Beta 18 needs a separate conversion rule or a preconverted file. The stock Lyrion configuration checked here has no MP3-to-FLAC rule. On beta 19 or later, let the player reconnect so LMS reads the new codec list. In **Settings → Advanced → File Types**, leave MP3 native playback enabled. A synchronized group can still require conversion when another player lacks a codec.

Beta 20 fixes early WAV and AIFF endings when a stereo frame spans the input buffer boundary. With Lyrion 9.0.3, both native MP3 variants played directly. The server converted the AAC-in-M4A fixture to FLAC.

Native inputs include **MP3, AAC (ADTS or M4A), Apple Lossless (ALAC), Ogg Vorbis, Ogg Opus, FLAC, Ogg FLAC, WAV, AIFF and raw PCM**. See [the emulator results](MUSE-RESULTS.md) for tested rates and containers.

The Muse shares the Squeezelite protocol, buffers, clock, PCM and FLAC paths with the S31. LMS uses the Espressif parser for MP3, AAC and Apple Lossless. Vorbis and Opus reuse the radio decoder code with independent state. All paths feed the same 32-bit stereo output. The original source determines the audio resolution. M4A files must have the movie index before the audio data (fast start). For other layouts, keep conversion available on the server.

The standalone radio, USB audio, AirPlay and Sendspin keep their own playback paths. Enabling an LMS format does not add it to the station URL parser.

## Audio path

The 32-bit build carries stereo PCM into the shared DSP and uses 32-bit I²S slots with a 24-bit DAC word. The ES8388 switches both converters to double speed above 50 kHz. The USB microphone continues to use its host rate. See [ES8388 tables 1 and 2, registers 13, 23 and 24](https://m5stack-doc.oss-cn-shenzhen.aliyuncs.com/1141/ES8388.pdf). The 96 kHz target is a digital test point. An I²S capture alone cannot establish the converter's analog performance. This board has no Bluetooth Classic audio receiver.

The network player fetches current metadata and a scaled JPEG from the connected LMS web service. Missing metadata, authentication or insufficient memory leaves the local logo visible. With more than one server, check **Active server** before testing. Enter the desired host to query it directly for its HTTP port. If the host ignores discovery, the fallback is port 9000. The `/setup` Wi-Fi editor is restricted to USB and the captive portal.

## Return to r35

The application starts at `0x400000` and has a 4 MiB slot. Check the actual partition table and device identity before writing. In the ZIP installer choose **Muse Radio S3 - Restore official r35**, or write only your saved official r35 application to that offset. A local rebuild of the standard profile can differ byte for byte from the published release. Verify it and restart. Wi-Fi, presets and pairings remain outside the application slot. The additional `muse_audio/lms1` setting can remain in NVS. A full backup is specific to one device and may contain private credentials.

## Tests

- `tools/bench-muse-edition.py` runs the built image in esp-emu with an isolated TAP, synthetic Wi-Fi profile and SlimProto fixture. Use `--codec flac --depth 24 --rate 96000 --exercise` for pause, disconnect, reconnection, setting persistence and separate channel FFT checks. Run under WSL with `unshare -Urn`, NumPy, ffmpeg and the esp-emu cosimulation tools. The lab directory contains the synthetic `sta-littlefs.bin` fixture.
- `node tools/check-muse-ui.cjs` checks the r35 and beta settings pages in headless Chrome with simulated services. Run `npm install --prefix build/muse-browser playwright-core` first.
- `python tools/muse-map.py <firmware.map> <report.csv>` attributes linked sections to libraries and objects.
- Host checks are under `targets/muse-radio/tests/audio-mode`. The LMS tests compile with `ENABLE_MUSE_LMS=1`. The EQ check also needs `MUSE_EQ_HOST_TEST`.
- Use `python tools/muse-endurance.py <radio-ip> results.jsonl` while a continuous FLAC 24/48 test track is playing through LMS. The default run is eight hours with a sample every ten seconds. Give the track two extra minutes for startup and polling. The monitor records playback time, sample rates, estimated CPU, memory, uptime, buffer events and failed queries. It does not record audio. Keep the computer and server powered. The monitor exits if the source changes.
- The older `lab-s3` command builds a separate emulator prototype with another flash layout. Keep that image off the physical Muse.

## Rebuilding the local kit

After building both Muse profiles in the full workspace, run `python tools/package-muse-edition.py <path-to-original-r35-firmware.bin>`. The tool checks the original r35 fingerprint, board family and update offset. It packages the two application images, the local loader and the reports. The separate Muse source archive includes the portions of the S31 tree required by this profile. Use the complete workspace to build the other targets.

## Community changes

Adapted the [cspot playback-state update](https://github.com/sle118/squeezelite-esp32/commit/1c3569dd61d35c62c56bd414df719da77c7d98c3), [pause handling](https://github.com/sle118/squeezelite-esp32/pull/601) and [low-memory web fallback](https://github.com/sle118/squeezelite-esp32/pull/593). The new output adapter bounds queue latency at zero as in [the pause fix](https://github.com/sle118/squeezelite-esp32/pull/591). It retains [background reconnection](https://github.com/sle118/squeezelite-esp32/pull/589). For [the S3 stability proposal](https://github.com/sle118/squeezelite-esp32/pull/562), this build keeps the native r35 N8R8 setup, memory reservation and captive portal. The no-server and reconnect tests cover that choice. Spotify Connect remains experimental. Playback-state changes do not demonstrate that Spotify's audio-key refusal has been fixed.
