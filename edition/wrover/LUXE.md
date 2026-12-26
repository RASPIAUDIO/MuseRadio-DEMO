# Muse Luxe • Unified firmware B65

[Open the USB configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-luxe) · [B65 release](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-b65)

Play a favorite internet station without a music server. AirPlay, Sendspin and Lyrion Music Server (LMS) can take over playback. When a remote session ends, the speaker can return to your station.

## Get started

![Luxe USB installer with First install unchecked and the separate Open settings over USB button](luxe-installer.png)

1. Connect the Luxe with a USB data cable. Open the link above in Chrome or Edge on a desktop computer. Select **Muse Luxe** and its Silicon Labs CP210x port.
2. **Already running unified firmware?** Start the speaker normally and choose **Open settings over USB**. The private B64 preview needs a one-time wired upgrade to switch to the new release signing key. Open **Install or repair B65** and leave **First install** unchecked. The installer checks the layout and Recovery before writing.
3. **Coming from another project?** Save a copy of your settings first. Only select **First install** on a Muse Luxe. This replaces the old firmware and clears the speaker settings. Keep USB connected until verification finishes. Never use a Muse Radio S3 or MnCast image.
4. Open **Wi-Fi** in the USB settings, enter your network details, then choose **Connect**. Once connected, open the IP shown in the settings on a device on the same network. USB also works without a Wi-Fi connection for local settings.

The Luxe uses USB for power and configuration. Audio playback uses the speaker or the analog jack. This release was designed for the ESP32-WROVER. The test speaker has 8 MiB of flash. The player and Recovery use the first 4 MiB.

## Listen and adjust

| Action | Control |
|---|---|
| Play or pause the station, or leave a remote source | Tap Play |
| Volume | Tap + or − |
| Next or previous station | Hold + or − for one second |
| Save a station | Choose a slot, then use **Edit preset** and **Save preset** |
| Change tone | Under **Now playing**, choose Flat, Balanced, Warm or Speech |
| Adjust the light | Move **Status LED** from 0% (off) to 100%. The default is 10%. |
| Pair with Music Assistant | Request pairing, then choose **Sendspin → Show code** in USB settings |

| Light | Meaning |
|---|---|
| 🟢 Green | Internet radio |
| 🔵 Blue | AirPlay |
| 🟣 Purple | Sendspin |
| 🩵 Cyan | LMS |
| Orange, blinking | Wi-Fi connection or setup |
| White, pulsing | Update check or restart into Recovery |
| Red | Audio initialization or station error |

## Update over Wi-Fi

Open the speaker’s local IP or the USB settings page. The speaker itself needs Wi-Fi and internet access, even if you start from USB.

1. Open **Firmware update** and choose **Check GitHub**.
2. Select **Review** to see the version. **Cancel** leaves playback running. The offer expires after ten minutes.
3. Choose **Install** to approve that version. Playback stops. Leave the speaker powered and connected to Wi-Fi.
4. Reopen settings when the speaker restarts and check the installed version.

Recovery checks the signed offer, model and downloaded image before writing. If a download fails before writing begins, the previous player remains available. If writing is interrupted, Recovery retries the approved version when power and Wi-Fi return. There is only one player slot. If Recovery cannot reach the original network or download the file, use USB repair.

## Build from source

From `edition`, with the [WROVER toolchain](README.md), choose separate output folders.

```powershell
python -B wrover/build.py F:/luxe-player --board muse-luxe --version 65 --public wrover/ota/luxe-release.der
python -B wrover/ota/configure.py F:/luxe-recovery --board muse-luxe --public wrover/ota/luxe-release.der
```

The virtual ESP-EMU flash layout differs from the physical layout. Never flash the virtual image. The public verification key is included for reproducibility. Use a separate development key pair for [isolated update tests](ota/README.md).
