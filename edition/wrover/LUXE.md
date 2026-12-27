# Muse Luxe · Unified firmware B67

[Install or configure over USB](https://apps.raspiaudio.com/SerialConfig/?device=muse-luxe) · [Download B67](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/luxe-b67) · [Bluetooth guide](LUXE-B67-BLUETOOTH.md) · [Home Assistant](LUXE-B66-ASSIST.md)

Play internet radio directly on the Muse Luxe. Connect a phone or computer over Bluetooth, play a podcast and pause it to get your station back. AirPlay, Sendspin and Lyrion Music Server (LMS) also work over Wi-Fi. You can listen without running a music server.

> **Before you update** · B67 is for the original ESP32-WROVER Muse Luxe. This version can **receive** a Multiroom stream. If you use your Luxe to **create** a group, keep your current firmware or host the group on another compatible player.

## Play over Bluetooth

1. **Hold + and − together for two seconds.** The status light flashes sky blue for up to two minutes. Alternatively, open **Bluetooth audio → Pair for 2 minutes** in USB or Wi-Fi settings.
2. On your phone or PC, select **Muse Luxe-XXXX**. Match the four characters shown in settings. Connecting leaves your station playing. If Windows shows the speaker as paired but disconnected, reopen pairing and select **Connect** in Windows.
3. **Start playback.** The light turns steady sky blue. Tap + or − for volume. Hold one button for a second to skip forward or back when your app supports it.
4. **Pause the phone or PC.** If the radio was playing, it resumes in a few seconds. If the app keeps sending silence, tap **PLAY** on the Luxe. Hold + and − together again to disconnect or cancel pairing.

![Bluetooth audio in USB settings with an example pairing name](luxe-bluetooth.png)

Discovery closes on connection, cancellation or timeout. Open it again to reconnect. The Luxe receives music from one device using Bluetooth Classic A2DP (SBC). It cannot send audio to headphones or act as a hands-free calling device. Bluetooth leaves the microphone setting unchanged.

In [three tests on a real Luxe](LUXE-B67-TEST.md), FIP resumed 2.5–3.0 seconds after the PC stopped streaming. The player was still connected to Bluetooth.

## Optional voice control

The microphone starts off on a fresh install. In **USB settings → Home Assistant**, select **Hold Play to talk** or **Hold Play + local Hey Jarvis** and choose **Apply**. Use **Show pairing key** to add the Luxe to Home Assistant through ESPHome. Hold PLAY until the light turns cyan, speak and release. With hands-free activation, say “Hey Jarvis” and wait for cyan. Wake detection runs on the speaker. Your configured Assist pipeline handles the question. [Set up Assist and review microphone privacy](LUXE-B66-ASSIST.md).

## Get started

![Luxe B67 installer with First install unchecked](luxe-installer.png)

1. Connect the Luxe with a USB data cable. Open the link above in Chrome or Edge on a desktop computer. Select **Muse Luxe** and its Silicon Labs CP210x port.
2. **Already running unified firmware?** Start the speaker normally and choose **Open settings over USB**. For a signed B65 installation, follow [Update over Wi-Fi](#update-over-wi-fi) below. The private B64 preview needs a one-time wired upgrade to switch to the new release signing key. Open **Install or repair B67** and leave **First install** unchecked. The installer checks the layout and Recovery before writing.
3. **Coming from another project?** Save a copy of your settings first. Only select **First install** on a Muse Luxe. This replaces the old firmware and clears the speaker settings. Keep USB connected until verification finishes. Never use a Muse Radio S3 or MnCast image.
4. Open **Wi-Fi** in the USB settings, enter your network details, then choose **Connect**. Once connected, open the IP shown in the settings on a device on the same network. USB also works without a Wi-Fi connection for local settings.

The Luxe uses USB for power and configuration. Audio playback uses the speaker or the analog jack. This release was designed for the ESP32-WROVER. The test speaker has 8 MiB of flash. The player and Recovery use the first 4 MiB.

## Listen and adjust

| Action | Control |
|---|---|
| Play or pause the station, or leave a remote source | Tap Play |
| Volume | Tap + or − |
| Next or previous station during radio playback | Hold + or − for one second |
| Save a station | Choose a slot, then use **Edit preset** and **Save preset** |
| Change tone | Under **Now playing**, choose Flat, Balanced, Warm or Speech |
| Adjust the light | Move **Status LED** from 0% (off) to 100%. The default is 10%. |
| Pair with Music Assistant | Request pairing, then choose **Sendspin → Show code** in USB settings |

| Light | Meaning |
|---|---|
| 🟢 Green | Internet radio |
| 🔵 Blue | AirPlay |
| Sky blue | Bluetooth pairing (flashing) or playback (steady) |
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
python -B wrover/lab/luxe.py F:/luxe-player --version 67 --bluetooth --public wrover/ota/luxe-release.der
python -B wrover/ota/configure.py F:/luxe-recovery --board muse-luxe --public wrover/ota/luxe-release.der
```

The virtual ESP-EMU flash layout differs from the physical layout. Never flash the virtual image. The public verification key is included for reproducibility. Use a separate development key pair for [isolated update tests](ota/README.md).
