# MnCast unified firmware · B69

**Internet radio, Bluetooth, AirPlay 2, Sendspin and Squeezelite for the original MnCast ESP32-WROVER.** Play a station directly over Wi-Fi or connect to Music Assistant or Lyrion Music Server (LMS).

[**Install or configure over USB**](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover) · [Release files](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-b69) · [Developer guide](edition/wrover/RELEASE.md) · [Muse Radio S3 guide](README-MuseRadio.md)

<p align="center"><img src="edition/wrover/preview.gif" width="384" alt="Simulated monochrome MnCast display with scrolling song title, artist and moving spectrum"><br><em>Simulated 128 × 64 OLED · sample track</em></p>

## B69 · Play from your phone or computer

1. Open [USB settings](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover) or visit the player's IP address over Wi-Fi. Select **Bluetooth audio → Pair for 2 minutes**.
2. On your phone or computer, select the **MnCast-XXXX** name shown on the OLED. The station keeps playing until your device starts sending audio.
3. Start a track. Use the encoder to adjust the volume, or use **Previous**, **Play**, **Pause** and **Next** in settings. The OLED shows the title and artist when the app sends them.
4. Pause playback to return to the station at its own volume. Resume on the same connection and MnCast recalls the Bluetooth level, including zero. If an app keeps sending silence, choose **Disconnect**. To reconnect, open the pairing window again.

The receiver plays stereo SBC at 44.1 or 48 kHz over Bluetooth Classic A2DP. Media controls, track details and two-way volume depend on the sender's AVRCP support. Bluetooth is an input only. Use the analog or optical output for speakers.

**Already on public B67 or B68?** In USB or Wi-Fi settings, select **Firmware update → Check GitHub → Review → Install B69**. Allow about 25 seconds for the check. Keep power and Wi-Fi connected through the restart. If you have an earlier private build already labeled B69, use the USB installer below to get the resume fix.

[What's new in B69](edition/wrover/B69.md) · [Bluetooth implementation and tests](edition/wrover/lab/B69.md) · [B68 playback and update checks](edition/wrover/B68.md)

## On the display

The OLED shows **artist, scrolling title and a 16-band spectrum** driven by playback audio. The player reads track information when the source provides it. On FIP it follows the station’s live selection as the schedule changes. When the current track is unknown, the station name stays visible. The spectrum works without metadata.

## Install B69 over USB

Use the **original 4 MB ESP32-WROVER MnCast** with a USB data cable. The S31, Muse Radio S3, Luxe and Proto use different firmware.

1. Connect the player to a computer, close serial monitors and open the [MnCast installer](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover) in desktop Chrome or Edge.
2. Leave **Erase all** unchecked. Select **Install MnCast B69**, choose the USB serial port and confirm the model. The same kind of USB adapter is used on different boards.
3. Keep power connected until **B69 verified** appears. Wait for startup, then choose **Open settings over USB** and select the port again.
4. In **Wi-Fi**, enter the network name and password and choose **Connect**. Under **Now playing**, choose a preset and press **Play station**.

**Already on a test build, even one labeled B69?** Run the public USB installer once to install the public Recovery and player together. For recognized installations it verifies the saved settings area before and after the upgrade. A matching version number alone does not establish which signing key the device trusts.

**Replacing an older player?** If the layout is unknown, the installer stops. Back up your settings first. Only use **Erase all** for a fresh installation when you accept losing Wi-Fi credentials, presets and preferences. The browser does not import historical Simple Radio or Squeezelite settings.

## Listen and adjust

| Action | On MnCast or in settings |
| --- | --- |
| Play or pause a station | Click the encoder. During network playback, click to leave the network source. |
| Change volume | Turn the encoder in **VOL** mode. |
| Change stations | Hold the encoder for one second for **TUNE**, then turn. Hold again for **VOL**. |
| Save a station | Select a preset, enter a name and a direct stream URL under **Edit preset**, then choose **Save preset**. There are 18 factory presets. |
| Adjust sound | Choose **Flat**, **Balanced**, **Warm** or **Speech**. Switch between analog DAC and optical S/PDIF, then restart for an output change. |
| Dim the RGB LED | Use **Now playing → Status LED**. The default is 10%. Set it to 0% for off. Expand **LED colors** for the legend. |

### Two ways to open settings

- **USB** works before Wi-Fi setup. Start the player normally and select [Open settings over USB](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover). Disconnect when done to free the port. USB carries serial configuration on this model, with no USB audio interface.
- **Wi-Fi** works from a phone or computer on the same network. Open the player's local IP in a browser. If no network is saved, join **MnCast-XXXX** with password **museradio** and open [192.168.4.1](http://192.168.4.1/). If the saved network is unreachable at startup, allow about 24 seconds for setup mode. Use a trusted network.

### Stream from other devices

- **AirPlay 2** — select the player from an AirPlay sender on the same network.
- **Sendspin** — start pairing in Music Assistant, then request the pairing code in the player's settings if prompted.
- **LMS** — enable Squeezelite in **Lyrion Music Server**. Leave the address blank for discovery or supply the server address and save.
- **Multiroom** — open **Multiroom**, choose **Find players**, pick a nearby compatible player and select **Share audio**. Choose both channels, left or right. Use **Stop sharing** to end the session.

## Future updates over Wi-Fi

Connect MnCast to Wi-Fi with internet access. From either settings interface, select **Firmware update → Check GitHub**. A newer release shows **Review**. Confirm **Install B…** within ten minutes or cancel. With B69 installed and no newer release, the player should report that it is current.

Updates start only after approval. Keep the player powered while Recovery downloads and verifies the signed player. Reopen settings after the restart to check the version. The [WROVER update channel](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-updates) is independent of the Muse Radio S3 release feed.

## Build and verification

[Build B69 and check signatures](edition/wrover/RELEASE.md) · [Pin map and drivers](edition/wrover/lab/driver/README.md) · [Settings protocol](edition/wrover/portal/README.md) · [Recovery layout](edition/wrover/ota/README.md) · [USB installer source](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/SerialConfig)

The Audio2 correction used in B68 completed 24 update checks during two hours of FIP playback on a physical MnCast. No audio buffers were lost during the checks. The player took about 25 seconds per check. One sample outside a check reported 0 Hz. The next sample showed 48 kHz again. The experimental push-to-talk microphone test is available over USB. B69 keeps Multiroom hosting and leaves out the experimental local Hey Jarvis detector to fit the 4 MB board.
