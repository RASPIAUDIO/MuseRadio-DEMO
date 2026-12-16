<div align="center">

# Muse Radio S3

**Internet radio, USB audio and wireless playback on one ESP32-S3.**

[Get r35](#install-r35) · [USB configurator](https://raspiaudio.github.io/SerialConfig/) · [Controls](#controls) · [Build](#build-from-source) · [Test notes](docs/network-audio-preview.md)

</div>

![Playback example. USB audio gives way to AirPlay 2 or Sendspin. When the stream ends, the radio switches back to live USB audio.](docs/playback.svg)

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

### Controls

| On the radio | While listening |
| :--- | :--- |
| **Tap CHECK** | Switch between the last station and USB. If the computer is silent, the screen shows *Waiting for USB audio*. |
| **Tap CHECK during AirPlay or Sendspin** | End the wireless session and return to the previous local source. |
| **Hold CHECK for 5 seconds** | Open Wi-Fi setup. |
| **Tap 1, 2 or 3** | Play the matching preset. The factory list starts with RFI, France Culture and FIP. |
| **Turn the volume knob** | Adjust listening level. The last six steps retain the original 1.5 dB spacing. |
| **Press the volume knob** | Tap to mute or unmute. Hold and release to toggle audio diagnostics. |

A sender can keep a paused session open. Stop playback or tap **CHECK** to switch back. Silent audio still counts as a live stream.

## Install r35

> [!IMPORTANT]
> The download is an **application update** for an 8 MB Muse Radio S3 already using the [network preview partition table](partitions-network-preview.csv). Its app starts at `0x400000`. The older Radio & more layout starts at `0x10000`. **Do not flash this file at the old address or at zero.**

**[Download the r35 application](bin/MuseRadio-S3-r35-app.bin)** · [SHA-256](bin/MuseRadio-S3-r35-SHA256SUMS.txt) · [Installation and layout check](docs/install-r35.md)

For an existing preview radio, the app-only update keeps the stored networks, station list and pairing data. Old volume settings are converted to the same output gain. For a first installation, follow the [build and installation guide](docs/install-r35.md) before changing the partition layout.

### Connect and configure

1. **Join Wi-Fi.** Hold **CHECK** for five seconds and scan the QR code. You can also join `MuseRadio-XXXX` with password `museradio` and open [192.168.4.1](http://192.168.4.1/) while connected to that access point.
2. **Open System.** On the same network, open `http://<radio-ip>/system`. Over USB, use Chrome or Edge, open the [RASPIAUDIO USB Configurator](https://raspiaudio.github.io/SerialConfig/), select **Open settings over USB** and choose the radio’s serial port.
3. **Choose your stations.** In **Radio Settings**, select a preset number, then choose a station or enter a stream URL. Changes stay on the radio.
4. **Set up streaming.** In **Services**, enable AirPlay 2 or Sendspin, save and restart. For Music Assistant, choose **Show pairing token** and enter it in the player’s pairing dialog. Keep the token private.
5. **Tune the sound.** Open **Sound** for the EQ and loudness controls. Use **Audio diagnostics** to check what the speaker is actually playing.

The System page and preset editor work through either connection. Changing saved Wi-Fi networks requires USB or the setup portal. The online configurator’s installer may offer a different firmware revision.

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
| **r35** | Flash readback, boot, ES8388 initialization and USB enumeration. The System page and preset editor matched byte for byte over USB and Wi-Fi. The volume curve and migration were checked in software. |
| **r34** | Five normal AirPlay 2 streams, one forced interruption and one Sendspin FLAC stream. All seven returned to USB, with 95 successful HTTP checks and no reboot during the run. |

The [bench log summary](docs/network-audio-preview.md#hardware-check-on-16-december-2026) includes dropped packets and test limits. The r34 run used test senders. A listening check of the new low-volume range is still welcome. Spotify Connect remains experimental and is outside these results.

## Project and credits

- [Muse Radio discussion](https://forum.raspiaudio.com/t/muse-radio-demo-app-fo-internet-radio-update/1214) · [Report an issue](https://github.com/RASPIAUDIO/MuseRadio-DEMO/issues) · [Changelog](CHANGELOG.md)
- [Radio-only branch](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/radio-only-stable) · [Earlier builds and USB display experiments](docs/earlier-builds.md)
- AirPlay support is an independent implementation based on [airplay-esp32](https://github.com/rbouteiller/airplay-esp32). It is not Apple-certified. Review the [upstream notices](network_audio_components/airplay2/UPSTREAM.md), including the [non-commercial terms](network_audio_components/airplay2/LICENSE), [v0.3.0 license](network_audio_components/airplay2/LICENSE-v0.3.0) and [exception](network_audio_components/airplay2/LICENSE-EXCEPTION-v0.3.0).
- [Sendspin library](network_audio_components/sendspin_lib) · [Noise-C](network_audio_components/muse_noise_c/LICENSE) · [ESP32-audioI2S](libraries/ESP32-audioI2S) · [cspot](third_party/cspot)
