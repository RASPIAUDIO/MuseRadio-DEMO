<div align="center">

# Muse Radio S3

**Internet radio, USB audio and wireless playback on one ESP32-S3.**

[Install r35](#install-r35) · [Controls](#controls) · [Screen tour](#screen-tour) · [Setup walkthrough](#setup-walkthrough) · [USB configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3&v=r35-auto) · [Build](#build-from-source) · [Test notes](docs/network-audio-preview.md)

</div>

![Front view of the Muse Radio. The top dial adjusts volume, the bottom dial selects stations, CHECK switches sources and buttons 1 to 3 play saved stations.](docs/guide/front.svg)

Play a station with a button, use the [Muse Radio](https://raspiaudio.com/product/muse-radio/) as your computer’s speaker and microphone, or send a track from Music Assistant. **Network preview r35** keeps the USB connection open while a wireless stream plays. When the stream ends, you hear what the computer is playing now. If you were listening to radio, the station reconnects.

## What's in r35

| Feature | What you can do |
| :--- | :--- |
| **AirPlay 2** | Start playback from a compatible sender. If the stream drops, playback returns to USB or radio after five seconds without new packets or buffered audio. |
| **Sendspin** | Pair with Music Assistant, play music and check the connection, current track and stream format in **System**. |
| **Internet radio** | Save up to 99 presets from the local catalog or your own URLs. Buttons **1**, **2** and **3** work even while the PC is playing. |
| **USB audio** | Use the stereo speaker and microphone at 16-bit / 44.1 kHz while the serial configurator stays available. |
| **Quiet listening** | Choose from 100 audible levels plus mute. The first 94 levels are spaced by 0.5 dB. The first step is 10.5 dB quieter than before, with the same maximum. |
| **Sound and display** | Adjust ten EQ bands and loudness at 44.1 or 48 kHz. The TFT shows an eight-band spectrum, track information and artwork when available. |
| **Diagnostics** | Check the active source, codec, input and output rates, synchronization and buffer events on the local web page. |

## Controls

**Try it first.** With Wi-Fi connected and music playing over USB, tap **3** to hear FIP on a factory setup. Tap **CHECK** (✓) to hear your computer again.

| On the radio | While listening |
| :--- | :--- |
| **Tap CHECK** | Switch between the last station and USB. If the computer is silent, the screen shows *Waiting for USB audio*. |
| **Tap CHECK during AirPlay or Sendspin** | End the wireless session and return to the previous local source. |
| **Hold CHECK for 5 seconds** | Open Wi-Fi setup. |
| **Tap 1, 2 or 3** | Play the matching preset. The factory list starts with RFI, France Culture and FIP. |
| **Turn the volume knob** | Adjust listening level. The last six steps retain the original 1.5 dB spacing. |
| **Press the volume knob** | Tap to mute or unmute. Hold for at least 1.2 seconds and release to open or close diagnostics. |
| **Turn the station knob** | Browse the preset list. Press the same knob to play the highlighted station. |

A sender can keep a paused session open. Stop playback or tap **CHECK** to switch back. Silent audio still counts as a live stream.

## Screen tour

| Internet radio | USB speaker | USB waiting |
| :--- | :--- | :--- |
| ![FIP playing with eight spectrum bars](docs/guide/radio.png) | ![USB Audio receiving PCM](docs/guide/usb.png) | ![Waiting for USB audio](docs/guide/waiting.png) |

If you see **Waiting for USB audio**, select Muse Radio as the computer’s audio output and start playback.

| AirPlay 2 | Sendspin track | Sendspin radio |
| :--- | :--- | :--- |
| ![AirPlay with track title and fallback logo](docs/guide/airplay.png) | ![Sendspin with example artwork and elapsed time](docs/guide/sendspin.png) | ![Sendspin with LIVE in place of elapsed time](docs/guide/live.png) |

AirPlay 2 appears as **AirPlay**. A source logo takes the place of missing artwork. Sendspin shows elapsed time when available and **LIVE** when the sender supplies no track position.

![Playback example. USB audio gives way to AirPlay 2 or Sendspin. When the stream ends, the radio switches back to live USB audio.](docs/playback.svg)

<details>
<summary><strong>More screens · Wi-Fi setup, station selection and audio diagnostics</strong></summary>

| Hold CHECK for 5 s | Turn the station dial | Hold volume for 1.2 s, then release |
| :--- | :--- | :--- |
| ![Settings portal with a demonstration QR code](docs/guide/portal.png) | ![Radio select with France Culture highlighted](docs/guide/choose.png) | ![USB audio diagnostics showing PCM at 44.1 kHz](docs/guide/info.png) |

Scan the QR on **your radio**. The example uses a fictional network. In the station list, press the dial to confirm. In diagnostics, hold the volume knob and release to close.

</details>

*The 320 × 240 screens are simulations using the [r35 playback renderer](RadioV01/PlaybackDisplay.cpp), [setup and selection routines](RadioV01/RadioV01.ino) and TFT fonts. Track names, artwork and audio levels are examples. The front drawing follows the [Muse Radio controls](https://raspiaudio.com/product/muse-radio/).*

## Install r35

**[Open the r35 web installer](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3&v=r35-auto)** in desktop Chrome or Edge with a USB data cable. If r35 is already running, skip the flash and go straight to [setup](#setup-walkthrough).

![Muse Radio installer with one Install r35 button and Erase all unchecked](docs/guide/connect.png)

1. Leave **Erase all** unchecked. Hold the BOOT button inside the headphone jack while powering on.
2. Click **Install r35**, select the ESP32-S3 bootloader port and wait for verification. The installer checks the flash layout before writing.
3. Restart the radio if needed and choose **Open settings over USB**. The serial port can change after reboot.

**What happens to my stations?** Compatible Radio Stable and Radio & more installations keep their existing station storage and Wi-Fi settings. A blank chip or an empty station partition on a recognized layout gets the factory defaults. If existing data is unrecognized, installation stops before writing.

> [!WARNING]
> **Erase all** wipes the entire flash, including Wi-Fi networks, custom presets, pairings and local settings. Select it only for a deliberate factory reset. A second confirmation is required.

<details>
<summary><strong>Manual installation · application binary, SHA-256 and partition layout</strong></summary>


> [!IMPORTANT]
> The standalone download below is an **application update** for an 8 MB Muse Radio S3 already using the [network preview partition table](partitions-network-preview.csv). Its app starts at `0x400000`. The older Radio & more layout starts at `0x10000`. **Do not flash this file at the old address or at zero.**

**[Download the r35 application](bin/MuseRadio-S3-r35-app.bin)** · [SHA-256](bin/MuseRadio-S3-r35-SHA256SUMS.txt) · [Installation and layout check](docs/install-r35.md)

For an existing preview radio, the app-only update keeps the stored networks, station list and pairing data. Old volume settings are converted to the same output gain. For a first installation, follow the [build and installation guide](docs/install-r35.md) before changing the partition layout.

</details>

## Setup walkthrough

### 1 · Connect over USB or Wi-Fi

**USB.** Start the radio normally. In the [configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3&v=r35-auto), click **Open settings over USB** and select the radio’s serial port. Use **Wi-Fi** for networks and **System** for stations, streaming and sound.

![USB settings toolbar showing the System and Wi-Fi tabs](docs/guide/toolbar.png)

**Already on Wi-Fi?** Open `http://<radio-ip>/system` from the same network. Replace `<radio-ip>` with the address your router assigned. This opens the same System settings. To change networks, use USB or the setup portal.

### 2 · Save a network

Select your network or type its exact name in **Manual SSID / hidden network**. Enter the password and use the eye icon to check it. Click **Save network**. The radio restarts and connects automatically.

![Wi-Fi tab showing a sample network, masked password, visibility button and Save network](docs/guide/wifi.png)

**Using a phone?** Hold **CHECK** for five seconds and scan the QR code on the radio. Alternatively, join `MuseRadio-XXXX` with the factory password `museradio`. If the portal does not open, visit [192.168.4.1](http://192.168.4.1/) while connected to that network.

### 3 · Put a station on button 3

1. Open **System → Radio Settings** and select **3**. On a factory setup this replaces FIP.
2. Type **FIP** in **Search**, select **FIP Jazz** and click **Put selected radio in preset**.
3. Tap **3** on the radio to listen. To restore FIP, repeat with **FIP** selected.

![Radio Settings showing preset 3 selected, a search for FIP and FIP Jazz selected before saving](docs/guide/presets.png)

For a station outside the catalog, use **Manual radio**. Enter a preset number, name and direct audio stream URL, then click **Save manual radio**.

<details>
<summary><strong>4 · Enable AirPlay 2 or pair Sendspin with Music Assistant</strong></summary>

In **System → Services**, enable the service you want, save its settings and click **Restart radio**. Reconnect after startup.

![Services panel with AirPlay 2 and Sendspin enabled and the Sendspin player name field](docs/guide/services.png)

- **AirPlay 2** — Select the Muse Radio from the sender’s AirPlay output list and start a track.
- **Sendspin** — Choose **Show pairing token** and paste the token into the Music Assistant pairing dialog for this player. Keep it private. Check **Sendspin status** for the connection and start playback in Music Assistant.

Tap **CHECK** during playback to return to the previous radio or USB source.

</details>

<details>
<summary><strong>5 · Adjust the EQ and check the audio path</strong></summary>

Under **System → Sound**, enable the ten-band equalizer, enter gain values in dB and choose **Save sound settings**. Try **Loudness compensation** at low volume. **Reset bands** returns the bands to zero. Save again to keep the change.

![Ten EQ bands from 31 Hz to 16 kHz, loudness compensation and save controls](docs/guide/sound.png)

Under **Audio diagnostics**, check the source, codec and input/output sample rates. If you hear gaps, watch whether **I²S short writes** or **Buffer events** increase during playback.

![USB audio diagnostics showing PCM at 44.1 kHz and zero USB underruns](docs/guide/diagnostics.png)

</details>

*Chrome screenshots use the r35 configurator with settings pages read from a Muse Radio over USB and replayed locally with example data. No pairing token is shown.*

## Build from source

Use PlatformIO Core with Python and Git. The [build profile](platformio.ini) pins Arduino ESP32 3.3.8 and uses ESP-IDF 5.5.4. Select the network profile explicitly.

```sh
git clone --branch radio-and-more --single-branch https://github.com/RASPIAUDIO/MuseRadio-DEMO.git
cd MuseRadio-DEMO
python -m platformio run -e muse_radio_network_preview
```

The application is written to `.pio/build/muse_radio_network_preview/firmware.bin`. The repository includes the USB serial protocol sources in [common/serial](common/serial). See [network audio notes](docs/network-audio-preview.md) for the gain curve, handover rules and test procedure.

## What we tested

| Firmware | Checks on a physical Muse Radio S3 |
| :--- | :--- |
| **r35** | Original Chrome web installer update, flash readback, boot, ES8388 initialization and USB enumeration. The System page and preset editor matched byte for byte over USB and Wi-Fi. The volume curve and migration were checked in software. |
| **r34** | Five normal AirPlay 2 streams, one forced interruption and one Sendspin FLAC stream. All seven returned to USB, with 95 successful HTTP checks and no reboot during the run. |

The [automatic web installer](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/SerialConfig) was tested with simulated flash, including Radio Stable and r35 images, blank storage, failed verification and explicit erase. Physical installation results above refer to the earlier installer.

The [bench log summary](docs/network-audio-preview.md#hardware-check-on-16-december-2026) includes dropped packets and test limits. The r34 run used test senders. A listening check of the new low-volume range is still welcome. Spotify Connect remains experimental and is outside these results.

## Project and credits

- [Muse Radio discussion](https://forum.raspiaudio.com/t/muse-radio-demo-app-fo-internet-radio-update/1214) · [Report an issue](https://github.com/RASPIAUDIO/MuseRadio-DEMO/issues) · [Changelog](CHANGELOG.md)
- [Radio-only branch](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/radio-only-stable) · [Earlier builds and USB display experiments](docs/earlier-builds.md)
- AirPlay support is an independent implementation based on [airplay-esp32](https://github.com/rbouteiller/airplay-esp32). It is not Apple-certified. Review the [upstream notices](network_audio_components/airplay2/UPSTREAM.md), including the [non-commercial terms](network_audio_components/airplay2/LICENSE), [v0.3.0 license](network_audio_components/airplay2/LICENSE-v0.3.0) and [exception](network_audio_components/airplay2/LICENSE-EXCEPTION-v0.3.0).
- [Sendspin library](network_audio_components/sendspin_lib) · [Noise-C](network_audio_components/muse_noise_c/LICENSE) · [ESP32-audioI2S](libraries/ESP32-audioI2S) · [cspot](third_party/cspot)
