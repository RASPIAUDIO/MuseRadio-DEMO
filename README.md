# MnCast unified firmware · B68

**Internet radio, AirPlay 2, Sendspin and Squeezelite for the original MnCast ESP32-WROVER.** Play a station directly over Wi-Fi or connect to Music Assistant or Lyrion Music Server (LMS).

[**Install or configure over USB**](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover) · [Release files](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-b68) · [Developer guide](edition/wrover/RELEASE.md) · [Muse Radio S3 guide](README-MuseRadio.md)

<p align="center"><img src="edition/wrover/preview.gif" width="384" alt="Simulated monochrome MnCast display with scrolling song title, artist and moving spectrum"><br><em>Simulated 128 × 64 OLED · sample track</em></p>

## B68 · Keep listening while checking for updates

Choose **Firmware update → Check GitHub** while a station is playing. The check now waits for any title lookup to finish and gives playback priority. Allow about **25 seconds** for the result. A check leaves the player running. Installing a release restarts it.

**Already on public B67?** Choose **Check GitHub → Review → Install B68** in USB or Wi-Fi settings. Keep the player online and powered until it restarts. Your Wi-Fi, presets, LED and volume settings carry over. The improvement applies to checks made after installing B68.

[Release notes and two-hour test results](edition/wrover/B68.md)

## On the display

The OLED shows **artist, scrolling title and a 16-band spectrum** driven by playback audio. The player reads track information when the source provides it. On FIP it follows the station’s live selection as the schedule changes. When the current track is unknown, the station name stays visible. The spectrum works without metadata.

## Install B68 over USB

Use the **original 4 MB ESP32-WROVER MnCast** with a USB data cable. The S31, Muse Radio S3, Luxe and Proto use different firmware.

1. Connect the player to a computer, close serial monitors and open the [MnCast installer](https://apps.raspiaudio.com/SerialConfig/?device=mangacast-wrover) in desktop Chrome or Edge.
2. Leave **Erase all** unchecked. Select **Install MnCast B68**, choose the USB serial port and confirm the model. The same kind of USB adapter is used on different boards.
3. Keep power connected until **B68 verified** appears. Wait for startup, then choose **Open settings over USB** and select the port again.
4. In **Wi-Fi**, enter the network name and password and choose **Connect**. Under **Now playing**, choose a preset and press **Play station**.

**Already on a test build, even one labeled B67?** Run the public USB installer once to install the public Recovery and player together. For recognized installations it verifies the saved settings area before and after the upgrade. A matching version number alone does not establish which signing key the device trusts.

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

Connect MnCast to Wi-Fi with internet access. From either settings interface, select **Firmware update → Check GitHub**. A newer release shows **Review**. Confirm **Install B…** within ten minutes or cancel. With B68 installed and no newer release, the player should report that it is current.

Updates start only after approval. Keep the player powered while Recovery downloads and verifies the signed player. Reopen settings after the restart to check the version. The [WROVER update channel](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/wrover-updates) is independent of the Muse Radio S3 release feed.

## Build and verification

[Build B68 and check signatures](edition/wrover/RELEASE.md) · [Pin map and drivers](edition/wrover/lab/driver/README.md) · [Settings protocol](edition/wrover/portal/README.md) · [Recovery layout](edition/wrover/ota/README.md) · [USB installer source](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/SerialConfig)

The Audio2 correction used in B68 completed 24 update checks during two hours of FIP playback on a physical MnCast. No audio buffers were lost during the checks. The player took about 25 seconds per check. One sample outside a check reported 0 Hz. The next sample showed 48 kHz again. The optional microphone path remains experimental.
