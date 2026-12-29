# MnCast unified firmware · B75

**Internet radio, Bluetooth, AirPlay 2, Sendspin and Squeezelite for the original MnCast ESP32-WROVER.** Play a station directly over Wi-Fi or connect to Music Assistant or Lyrion Music Server (LMS).

[**Install or configure over USB**](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover&v=b75) · [Release files](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-b75) · [Developer guide](edition/wrover/RELEASE.md) · [Muse Radio S3 guide](README-MuseRadio.md)

<p align="center"><img src="edition/wrover/preview.gif" width="384" alt="Simulated monochrome MnCast display with scrolling song title, artist and moving spectrum"><br><em>Simulated 128 × 64 OLED · sample track</em></p>

## What's new in B75

**Review the next update from the silver knob.** MnCast now checks GitHub over Wi-Fi while your music plays. Only a newer, signed MnCast release triggers the OLED alert. You decide when to install it.

**Still on B74?** Start with **Firmware update → Check GitHub → Review → Install B75** in USB or Wi-Fi settings. The OLED alerts start with the next release after B75.

| 1 · Click to review | 2 · Click to install or turn to postpone |
| :---: | :---: |
| <img src="edition/wrover/guide/mncast-b75-notice.png" width="300" alt="B76 click to view banner over the live spectrum"> | <img src="edition/wrover/guide/mncast-b75-review.png" width="300" alt="Install update? Click to install or turn for later"> |

*OLED examples from the emulator. B76 is a simulated update used to demonstrate B75.*

[How updates work](#future-updates-over-wi-fi) · [Install over USB](#install-b75-over-usb) · [B75 release notes and test results](edition/wrover/B75.md)

## Pair directly from your phone

**Bluetooth pairing is on by default.** Select the **MnCast-XXXX** name in your phone or computer’s Bluetooth list. The station keeps playing until your device sends audio.

| Bluetooth audio | Sendspin with Music Assistant |
| :---: | :---: |
| <img src="edition/wrover/guide/bluetooth-name.png" width="300" alt="Example OLED showing Bluetooth name MnCast-1234"> | <img src="edition/wrover/guide/sendspin-code.png" width="300" alt="Example OLED showing six large digits split into two groups"> |
| Select the name shown on your OLED. No PIN required. | Enter all six digits shown on your OLED, including any leading zero. |

*Simulated OLED screens. Your device name and temporary code will differ.*

### Bluetooth audio

1. Turn on MnCast. The name appears briefly on the OLED. If you miss it, open [USB settings](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover) or visit the player's IP address over Wi-Fi. Select **Bluetooth audio → Show name on display** to see it again for ten seconds.
2. Select your MnCast and play a track. Turn the encoder to adjust the volume or use **Previous**, **Play**, **Pause** and **Next** in settings. The OLED shows the title and artist when the app sends them.
3. Pause the stream to hear the previous station at its own volume. Resume on the same connection to restore the Bluetooth level, including zero. If an app keeps sending silence, select **Disconnect**.

**Which source comes back?** Starting Bluetooth audio ends the AirPlay session. Stopping Bluetooth brings back your local station if it was playing. To hear AirPlay again, select MnCast and press Play in your sender.

If your phone was already streaming before you started AirPlay, pause and restart the Bluetooth track to switch back.

**Can't see your player?** Only one Bluetooth sender can connect at a time. A previously paired computer may have reconnected automatically. Disconnect it first. MnCast becomes discoverable again as soon as the connection closes.

### Limit pairing in shared spaces

Nearby devices can connect without a PIN while automatic pairing is on and the input is free. To restrict access, clear **Bluetooth audio → Allow pairing automatically** over USB or Wi-Fi. The choice survives a restart. Choose **Pair for 2 minutes** whenever you want to connect. Turning off automatic pairing preserves the current connection. Use **Disconnect** to end it.

<img src="edition/wrover/guide/bluetooth-settings.png" width="386" alt="Bluetooth audio in USB settings with Allow pairing automatically checked and Show name on display below">

### Sendspin pairing

Start pairing in Music Assistant. When it requests a code, read the six digits on the OLED from left to right. The screen shows two groups of three digits. You can also select **Sendspin → Show code** in USB settings. The Wi-Fi page keeps this code private. If it expires, start pairing again in Music Assistant.

### Switch players in Music Assistant

If you see two entries for the same MnCast, check the protocol in **Players**. Leave the AirPlay entry on **Automatic**. While AirPlay is playing, select the **Sendspin** entry for the same unit and start a track. Pairing or browsing alone will not switch sources. Stopping Sendspin brings back the previous local station if it was playing. To use AirPlay again, start playback on the AirPlay entry.

### Update an existing MnCast

On public **B67, B68, B69, B70, B72, B73 or B74**, open **Firmware update → Check GitHub → Review → Install B75** in USB or Wi-Fi settings. Allow about 30 seconds for the check. Keep power and Wi-Fi connected through the restart.

[B74 Bluetooth playback](edition/wrover/B74.md) · [B73 Sendspin and radio metadata](edition/wrover/B73.md) · [B72 playback and spectrum](edition/wrover/B72.md) · [B70 pairing](edition/wrover/B70.md) · [B69 Bluetooth and volume](edition/wrover/B69.md) · [B68 playback and update checks](edition/wrover/B68.md)

## On the display

The OLED shows **artist, scrolling title and a 16-band spectrum**. FIP can supply a song, a programme name or neither. When no details are available the station name stays visible. On Sendspin, the music server controls which details are available. The spectrum works independently of the text.

<a id="install-b74-over-usb"></a>

## Install B75 over USB

The USB installer accepts the **original MnCast ESP32-WROVER with 4 MB or 8 MB of flash**. Both use the same B75 firmware in the first 4 MB. The S31, Muse Radio S3, Luxe and Proto use different firmware.

[![USB Configurator with Install MnCast B75 on the left and Open settings over USB on the right](edition/wrover/guide/mncast-b75-installer.png)](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover&v=b75)

*Already running B75? Choose **Open settings over USB** to edit your stations or change the audio output without reinstalling.*

1. Connect the player with a USB data cable, close PyFlasher and any serial monitors, and open the [MnCast installer](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover&v=b75) in desktop Chrome or Edge. Check that the page says **4 MB or 8 MB**.
2. Leave **Erase all** unchecked. Select **Install MnCast B75**, choose the USB serial port and confirm the model. The same kind of USB adapter is used on different boards.
3. When **Connecting to MnCast…** appears, press the silver knob straight down and hold it. Release it when **Downloading and verifying B75…** appears or if an error appears.
4. Keep USB connected until **B75 verified** appears. Wait for startup, then choose **Open settings over USB** and select the port again.
5. In **Wi-Fi**, enter the network name and password and choose **Connect**. Under **Now playing**, choose a preset and press **Play station**.

[Watch the original B74 knob demonstration. The timing is the same on B75.](https://raspiaudio.github.io/SerialConfig/mncast-b74-usb.gif)

**Already on an earlier test build labeled B75?** OTA only offers higher version numbers. Run the public USB installer once to check the Recovery and player and replace any mismatched parts. For recognized installations it verifies the saved settings area before and after the upgrade. A matching version number alone does not establish which signing key the device trusts.

**Replacing an older player?** If you see **Unknown layout**, back up your settings first. Only use **Erase all** for a fresh installation. It permanently clears the entire flash chip, including the upper 4 MB on an 8 MB unit. Normal upgrades leave that space untouched. The browser does not import historical Simple Radio or Squeezelite settings.

**Using a standalone flasher?** The release file `mangacast-wrover.bin` contains only the player. Never write it at address zero. Use the USB installer or see the [USB parts and offsets](edition/wrover/RELEASE.md).

## Listen and adjust

| Action | On MnCast or in settings |
| --- | --- |
| Review a firmware offer | While **CLICK TO VIEW** is visible, the knob controls the update. Turn once to dismiss the offer and return to normal controls. |
| Play or pause a station | Click the encoder. During network playback, click to leave the network source. |
| Change volume | Turn the encoder in **VOL** mode. |
| Change stations | Hold the encoder for one second for **TUNE**, then turn. Hold again for **VOL**. |
| Save a station | Select a preset, enter a name and a direct stream URL under **Edit preset**, then choose **Save preset**. There are 18 factory presets. |
| Adjust sound | Choose **Flat**, **Balanced**, **Warm** or **Speech**. See [Choose the audio output](#choose-the-audio-output) to switch between analog and optical. |
| Dim the RGB LED | Use **Now playing → Status LED**. The default is 10%. Set it to 0% for off. Expand **LED colors** for the legend. |

### Two ways to open settings

- **USB** works before Wi-Fi setup. Start the player normally and select [Open settings over USB](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover). Disconnect when done to free the port. USB carries serial configuration on this model, with no USB audio interface.
- **Wi-Fi** works from a phone or computer on the same network. Open the player's local IP in a browser. If no network is saved, join **MnCast-XXXX** with password **museradio** and open [192.168.4.1](http://192.168.4.1/). If the saved network is unreachable at startup, allow about 24 seconds for setup mode. Use a trusted network.

### Choose the audio output

1. Open settings over USB or Wi-Fi. Under **Now playing → Audio output**, choose **Optical (S/PDIF)** for an optical receiver or **Analog (DAC)** for a line input.
2. Check **Active now**. If it still shows the previous output, restart MnCast once.
3. Reopen settings and confirm that **Active now** matches the output you selected.

<img src="edition/wrover/guide/mncast-optical-output.png" width="455" alt="Optical S/PDIF selected while Analog DAC remains active until MnCast restarts">

*Example from the B74 settings simulator, just before restarting.*

### Stream from other devices

- **Bluetooth** — receive stereo SBC at 44.1 or 48 kHz over Bluetooth Classic A2DP. Controls, track details and two-way volume depend on the sender’s AVRCP support. Bluetooth is an input only. Use the analog or optical output for speakers.
- **AirPlay 2** — select the player from an AirPlay sender on the same network.
- **Sendspin** — [pair with Music Assistant](#sendspin-pairing) using the code on the OLED.
- **LMS** — enable Squeezelite in **Lyrion Music Server**. Leave the address blank for discovery or supply the server address and save.
- **Multiroom** — open **Multiroom**, choose **Find players**, pick a nearby compatible player and select **Share audio**. Choose both channels, left or right. Use **Stop sharing** to end the session.

## Future updates over Wi-Fi

After 45 seconds of stable Wi-Fi, B75 checks GitHub for a signed update. It checks again every 24 hours, or after an hour if a check fails. The check downloads just 121 bytes of release information. It never starts an installation on its own.

1. **CLICK TO VIEW** replaces the top line for 20 seconds. Click once to review the version.
2. On **INSTALL UPDATE?**, make a separate click to install. A quick double click cannot confirm. To keep listening, turn the knob or wait 30 seconds. The remote cannot approve an update.
3. When **UPDATING** appears, keep power and Wi-Fi connected through the restart. Audio stops and the display may go blank while Recovery downloads and verifies the player. Look for **UPDATE COMPLETE** after restart.

Missed the alert? Choose **Firmware update → Check GitHub → Review** in USB or Wi-Fi settings. Confirm within ten minutes or check again. The player needs internet access even when using USB settings. The [WROVER update channel](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-updates) is independent of the Muse Radio S3 feed.

## Build and verification

[Build B75 and check signatures](edition/wrover/RELEASE.md) · [Pin map and drivers](edition/wrover/lab/driver/README.md) · [Settings protocol](edition/wrover/portal/README.md) · [Recovery layout](edition/wrover/ota/README.md) · [USB installer source](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/SerialConfig)

See the [B75 update checks](edition/wrover/B75.md#verification), [B74 Bluetooth endurance results](edition/wrover/B74.md#verification), the [B73 hardware results](edition/wrover/B73.md#verification) for the AirPlay, Sendspin and Bluetooth tests and [B68](edition/wrover/B68.md) for the two-hour OTA check test. The experimental push-to-talk microphone test is available over USB. B75 keeps Multiroom hosting and leaves out the experimental local Hey Jarvis detector to fit the 4 MB board.
