# Changelog

## Network preview r35 · 2026-12-16

- Added 100 audible volume settings, 0.5 dB steps through level 94, a lower minimum and gain-preserving migration from 31 levels.
- Added AirPlay 2 and Sendspin playback with automatic return to USB or radio. CHECK releases a network stream. Presets can override USB.
- Freed internal memory for streaming and bounded RTSP I/O waits. A stalled stream releases the speaker even if the sender never closes its session.
- Kept the microphone and the USB settings port available alongside USB playback. Adapted microphone sampling to the playback clock.
- Added a shared System page with service settings, pairing, station presets, audio diagnostics, ten EQ bands and loudness. Stabilized the setup QR screen and added a password visibility toggle.
- Added a dedicated [network partition layout](partitions-network-preview.csv). Read the [update instructions](docs/install-r35.md) before flashing.

## 2.0-rc2 - Unreleased

- Disabled the experimental USB Display interface in the integrated build after it left the local TFT black and enumerated with a Windows driver error.
- Kept the physical TFT, USB Audio and microphone, Spotify Connect, AirPlay, local radio and Wi-Fi portal enabled.

## 2.0-rc1 - Unreleased

- Added the reproducible `muse_radio_radio_and_more` environment with Arduino ESP32 3.3.8, ESP-IDF 5.5.4, 8 MB flash, and 8 MB PSRAM.
- Combined local internet radio, Spotify Connect, experimental AirPlay 1/RAOP, USB Audio, USB microphone, and USB display in one build.
- Added a central audio-mode controller with deterministic priority: USB Audio, Spotify, AirPlay, then radio.
- Prevented inactive sources from writing PCM or changing the ES8388 codec volume.
- Added a guarded radio resume after Spotify, AirPlay, or USB playback ends.
- Ported the radio-stable LittleFS protections: mount without formatting, atomic writes, backup recovery, validated settings, and a PSRAM preset cache.
- Kept radio presets local and disabled the legacy remote station-list update path.
- Added multi-network Wi-Fi management, local radio catalog search, up to 99 presets, manual stream entry, and manual hidden-SSID entry.
- Changed settings access to a 5-second ADC check-button hold; ADC buttons 1, 2, and 3 directly select presets 1, 2, and 3.
- Added captive-portal exit with the check button and automatic return after 60 seconds without a client.
- Preserved full-scale PCM and mapped USB, Spotify, and AirPlay volume to the ES8388 codec, with delayed atomic persistence.
- Updated the embedded France Culture preset to the direct Radio France Icecast stream.
- Removed legacy `/mode`, `/QR`, `/ssid`, and `/pwd` files from the public LittleFS image.

## 1.8-display-poc - Unreleased

- Added isolated `muse_radio_usb_display_poc` PlatformIO environment with `ENABLE_USB_AUDIO=1` and `ENABLE_USB_DISPLAY=1`.
- Added a TinyUSB vendor display interface alongside UAC speaker output for a Windows USB extended-screen POC.
- Added `UsbDisplayService` with PSRAM frame buffers, JPEG/RGB565 frame receive, 320x240 landscape validation, TFT rendering, frame-drop counters, and latched display-active state.
- The display POC uses VID `0x303A`, PID `0x2986`, and vendor interface string `esp32s3udisp0_R320x240_Ejpg4_Fps10_Bl65536` for the Espressif Windows driver path.
- Raised the USB display POC target from 5 FPS to 10 FPS while keeping audio-first frame dropping.
- Fixed USB display color rendering by pushing RGB565 frames with the byte order expected by the TFT_eSPI ST7789 path.
- Removed local USB status overlays in the display POC so Windows-rendered frames are not covered by firmware text.
- Reverted the mono USB audio test after issue research showed similar UAC glitches in mono, and kept 16-bit / 44.1 kHz stereo for Windows compatibility.
- Bypassed the raw PCM software gain/EQ path so USB, Spotify, and AirPlay PCM keep their source level while volume remains codec-driven through the ES8388.
- Corrected the local UAC speaker cadence for 44.1 kHz with fractional frame reads, restored the default 10 ms UAC interval, and fixed the new-play timeout unit.
- Documented the UAC distortion root cause: integer 44.1 kHz consumption drifted to 44.0 kHz and created buffer pressure.
- Added USB audio diagnostics for UAC bytes, buffered milliseconds, drops, underruns, I2S write latency, and host volume.
- Lowered USB display rendering priority and drop frames when the USB audio buffer is below the safe threshold.
- USB display activity stops internet radio and remains latched; screen inactivity no longer resumes radio.
- Added a last-frame cache and 3 s replay keepalive so static USB display images stay visible.
- Ignore incoming all-black blanking frames when a previous Windows frame is available.
- Disabled backlight sleep across modes on the experimental branch.
- Documented the Espressif Windows driver path in `tools/windows_usb_display_driver/README.md`.
- Added `bin/MuseRadio-DEMO-V1.8-display-poc-factory-full.bin`, a full flash image with LittleFS included at `0x310000`.
- Added a POC USB microphone profile: stereo 16-bit / 44.1 kHz UAC input from the ES8388 ADC on the Muse Radio differential microphones.
- Extended the local `ESP32-audioI2S` copy with optional I2S RX and `readRawPCM16()` so USB mic capture shares the same I2S clocking path instead of creating a competing driver.
- Applied the Muse Radio ADC/ALC microphone setup from `RASPIAUDIO/Muse_library` and fixed 44.1 kHz microphone packet cadence with the same fractional-frame strategy as speaker output.
- Bumped the USB descriptor serial/product suffix to `A441M2` so Windows re-enumerates the new speaker + microphone profile.
- Tuned the ES8388 USB microphone path for lower static noise: kept the two-pair differential routing, reduced ADC PGA from +24 dB to +21 dB, switched ADC serial output to 32-bit slots to match the shared I2S clocking, and used the ES8388 guide's gated voice ALC profile.
- Inverted the ES8388 right ADC microphone polarity so the two differential mic channels no longer cancel when monitored or mixed as stereo.
- Added one shared master volume path for internet radio and USB audio: Windows UAC volume updates the radio knob state, knob/remote/mute send USB HID consumer volume/mute keys back to Windows, and actual gain is applied through ES8388 output registers rather than PCM attenuation.
- Increased USB speaker buffering for display jitter and kept PCM unattenuated so USB audio quality depends on ES8388 codec gain, not software volume.
- Fixed first boot with no saved Wi-Fi credentials in the USB display POC by starting the captive portal in the background, so USB display/audio can enumerate without the setup path blocking or reboot-looping.
- Renamed the USB product, UAC control interface, speaker stream, and microphone stream to `Muse Radio`, and bumped the USB descriptor serial suffix to `A441M4` so Windows re-enumerates the updated names.
- Merged Spotify Connect and experimental AirPlay 1/RAOP into the USB display POC environment so one firmware can expose USB display, USB speaker, USB microphone, Spotify, AirPlay, and internet radio together.
- Restored captive-portal QR display priority in the USB display POC: the portal now always draws the real Wi-Fi QR code on the TFT, and USB display frames are suppressed while the portal, Spotify, or AirPlay local screens are active.

## 1.7 - 2026-05-07

- Added Windows-first USB Audio Class output to the main `muse_radio` firmware with `ENABLE_USB_AUDIO=1`.
- Added `UsbAudioService` around Espressif `usb_device_uac` 1.2.3 and TinyUSB UAC speaker output.
- Vendorized `usb_device_uac` locally and patched only the CMake descriptor build path needed by PlatformIO.
- The UAC profile is output-only PCM stereo, 16-bit, 44.1 kHz; ES8388 microphone/UAC input is deferred.
- USB product descriptor is `Muse Radio`; endpoint naming remains Windows-dependent.
- USB PCM is queued from the UAC OUT callback and written through the existing `Audio::writeRawPCM16(..., 44100, 2)` path, avoiding a second I2S TX driver.
- Hardened USB audio against transient crackles by moving UI/radio switching out of the UAC callback, lowering UAC bandwidth from 48 kHz to 44.1 kHz, increasing the UAC speaker interval to 50 ms, adding a 50 ms preroll, aggregating USB packets into 20 ms I2S writes, and logging drop/underrun counters.
- USB Audio now initializes before Wi-Fi setup so Windows can enumerate the sound card even when Wi-Fi falls back to the captive portal.
- Disabled the Improv serial/USB CDC startup path in the USB Audio build because the native USB link is owned by UAC.
- Internet radio stops when USB audio becomes active and resumes after a short inactivity/disconnect guard.
- Windows host volume and mute events now map to the ES8388 codec volume/mute path instead of software PCM attenuation.
- Added a minimal TFT `USB Audio` status screen.
- Refactored PlatformIO environments so the main firmware builds as Arduino + ESP-IDF with USB Audio, while Spotify and AirPlay POC environments remain isolated.
- Bumped the displayed firmware version and Improv device version to 1.7.

## 1.6 - 2026-05-06

- Added an isolated `muse_radio_airplay_poc` PlatformIO environment with `ENABLE_AIRPLAY=1`.
- Added an experimental AirPlay 1/RAOP receiver POC; this is source-available, unofficial, and not Apple/MFi certified.
- Added `AirPlayService` with ready, active, inactive, metadata, and volume events.
- Added a local `muse_airplay_raop` component for RAOP/RTSP, RTP, ALAC decode, mDNS advertisement, and PCM output.
- Added `GET /info` plist handling, numeric RTSP session IDs, and raw L16/44.1 kHz PCM receive support so `pyatv` can stream AirPlay 1 test audio from Windows without iTunes.
- Added `tools/airplay_sine_test.ps1` to scan the Muse RAOP endpoint and stream a generated sine wave with pinned `pyatv==0.17.0`.
- Reused the existing raw 44.1 kHz / 16-bit stereo PCM path in `ESP32-audioI2S` so AirPlay shares the Muse ES8388 I2S driver.
- Added a minimal TFT `AirPlay` screen with title and artist metadata when the sender provides it.
- AirPlay volume now drives the ES8388 codec output and radio playback resumes after AirPlay disconnects.
- Fixed the AirPlay POC boot crash caused by RAOP/RTP static tasks using an invalid default core ID on ESP-IDF 5.5.
- Hardened the Wi-Fi setup portal and manual fallback against empty scans and oversized manual password input.
- Kept AirPlay 2 out of scope for this release because current ESP32 AirPlay 2 options need separate licensing and integration review.
- Isolated the `cspot` CMake build so Spotify-specific sources are only built in `muse_radio_spotify_poc`.
- Added `bin/MuseRadio-DEMO-V1.6-airplay-poc-app.bin` for data-preserving updates and `bin/MuseRadio-DEMO-V1.6-airplay-poc-factory-full.bin` for full factory flashes with LittleFS included at `0x310000`.
- Bumped the displayed firmware version and Improv device version to 1.6.

## 1.5 - 2026-05-05

- Stabilized Spotify Connect playback after the initial 1.4 POC.
- Fixed Spotify audio fetching through the Spotify `spclient` storage-resolve endpoint with protobuf CDN URL parsing.
- Added Spotify pause/resume handling in the local `cspot` track player.
- Changed Spotify volume handling to drive the ES8388 codec output directly, avoiding software attenuation of PCM samples.
- Added a short guard before radio resume after Spotify disconnects to reduce I2S/network task races.
- Bumped the displayed firmware version and Improv device version to 1.5.

## 1.4 - 2026-05-05

- Added an isolated `muse_radio_spotify_poc` PlatformIO environment with `ENABLE_SPOTIFY_CONNECT=1`.
- Added a native Spotify Connect POC using vendored `cspot` from `1b07a9c00ba6d5e878e5b33dcbf89bff493cde26`, with nested `bell` vendored from `e83737367a08b5a5a1f652a7ecb97a0d926929dd`.
- Added `SpotifyConnectService` wiring for ZeroConf setup, LittleFS auth cache at `/spotify_auth.json`, Spotify active/inactive events, and radio resume after Spotify disconnects.
- Added a minimal TFT `Spotify Connect` status screen; LVGL remains out of scope for this version.
- Added raw 44.1 kHz / 16-bit stereo PCM output to the local `ESP32-audioI2S` copy so Spotify PCM can reuse the Muse ES8388 I2S path.
- Added reproducible nanopb/protobuf generated files for the `cspot` build and PlatformIO/ESP-IDF compatibility shims.
- Bumped the displayed firmware version and Improv device version to 1.4.
- Documented the GPLv3/source-public direction, Spotify Premium requirement, and unofficial `cspot` risk.

## 1.3 - 2026-05-04

- Added a fallback captive Wi-Fi setup portal at `http://192.168.4.1` when no saved network connects.
- Display a real Wi-Fi QR code for the fallback `MuseRadio-XXXX` access point on the TFT.
- Added an OK/encoder button shortcut from the captive portal screen to manual credential entry.
- Documented `firmware.with-data.bin`, a single flash image that includes the LittleFS data partition at `0x310000`.
- Defaulted fresh installs without `/mode` to Wi-Fi mode so the captive portal starts on first boot.
- Bumped the displayed firmware version and Improv device version to 1.3.

## 1.2 - 2026-05-04

- Added PlatformIO support for the Muse Radio ESP32-S3 build.
- Moved the build to pioarduino stable with Arduino ESP32 core 3.3.8.
- Updated `ESP32-audioI2S` to 3.4.5.
- Enabled the ESP32-S3 N8R8 board profile for 8 MB flash and 8 MB PSRAM.
- Confirmed PSRAM detection on boot.
- Documented the combined `firmware.factory.bin` image, which must be flashed at address `0x0`.
- Fixed TFT startup on ESP32-S3 by selecting HSPI and enabling the backlight.
- Fixed ES8388 output with the new audio library by passing MCLK on GPIO0 to `audio.setPinout`.
- Migrated audio metadata handling to the new `Audio::audio_info_callback` API.
- Adapted bundled compatibility libraries for Arduino ESP32 3.x timer, Wi-Fi, and GPIO register changes.
- Disabled legacy factory I2S audio tests by default because the old I2S driver conflicts with the new ESP-IDF 5 I2S driver.
