# Muse Radio unified firmware

**Play a station with one button. Use the same radio as your USB speaker, your multiroom player or the voice of Home Assistant.** Internet radio, USB audio and AirPlay work without Lyrion Music Server (LMS). Share a station with a second Muse over Wi-Fi, or add LMS for a shared library.

<p align="center">
  <a href="edition/docs/guide/b62/"><img src="edition/docs/guide/b63/fip.png" width="31%" alt="FIP with the spectrum display"></a>
  <a href="edition/docs/guide/b62/"><img src="edition/docs/guide/b63/vu.png" width="31%" alt="FIP with the analog VU meter"></a>
  <a href="edition/docs/guide/b62/"><img src="edition/docs/guide/b63/clock.png" width="31%" alt="The dim clock in Smart Idle"></a>
  <br>
  <em>Live radio, analog meter and clock · B63 simulator captures on pure black</em>
</p>

<p align="center">
  <a href="https://apps.raspiaudio.com/SerialConfig/?device=muse-s3"><img src="edition/docs/guide/install-in-browser.svg" width="440" alt="Install Muse Radio unified firmware or open its USB settings"></a>
  <br>
  <strong>B66</strong> · <a href="edition/docs/guide/b62/"><strong>Illustrated user guide</strong></a> · <a href="#install-b66">Installation</a> · <a href="https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/muse-b-66">Release notes</a> · <a href="edition/tools/emulator/README.md">Simulator</a>
</p>

### New in B66 · Stop the station or just mute it

**Click the lower dial** while a station is playing to stop the stream. Click again to rejoin the live broadcast. **Click the upper dial** to silence the speaker while the station keeps playing. In LMS, the lower dial still pauses and resumes playback.

<p align="center">
  <img src="edition/docs/guide/b66/muted.png" width="31%" alt="MUTED with an active spectrum and the speaker at zero">
  <img src="edition/docs/guide/b66/stopped.png" width="31%" alt="STOPPED with the station name and a flat spectrum">
  <img src="edition/docs/guide/b66/paused.png" width="31%" alt="PAUSED on the Squeezelite playback screen">
  <br>
  <em>Upper dial on radio · Lower dial on radio · Lower dial in LMS. Screens captured in the B66 simulator.</em>
</p>

**Cleaner LMS playback.** B66 fixes distortion when LMS combines loud left and right channels into mono. It also limits excessive ReplayGain boosts and protects crossfades against overflow. [Check your track on a phone or computer](#check-lms-audio) · [See the B65 and B66 measurements](edition/recovery/B66.md#umik-1-bench-comparison).

<details>
<summary>Previous release · B65 · Hear when to speak</summary>

With [Home Assistant](#connect-home-assistant) connected, say **“Hey Jarvis”** or your chosen wake word. A short tone tells you when the Muse starts listening, whether music is playing or paused. If Assist asks a follow-up question, you’ll hear the tone again when it’s your turn.

**Wake sound** is on by default and follows the radio’s volume and mute settings. Prefer silence? Turn it off in **Settings → Voice → Wake sound**. Your wake word and microphone settings stay the same.

[Set it up on the radio, over Wi-Fi or via USB](edition/recovery/VOICE.md#b65--hear-when-to-speak) · [B65 release notes and tests](edition/recovery/B65.md)

</details>

<details>
<summary>B64 · Live radio and USB source selection</summary>

- **Live radio.** Spotify Connect could interrupt a station while reconnecting in the background. B64 disables the native receiver. You can still play Spotify through AirPlay from a compatible device or over USB from your computer.
- **Source selection.** Tap **✓** to cycle through available sources. On battery or a charger, go straight from Radio to Squeezelite when LMS is available. Connect a computer and USB audio joins the list, even when the computer is silent.
- **Start-up.** If you saved USB as your preferred source and leave your computer behind, the Muse starts on Radio. Connect your computer before the next start and your USB preference applies again.

**On our test Muse** · During 30 minutes of FIP with Hey Jarvis enabled, the audio output counter recorded zero underruns. The previous 30-minute test with Connect running recorded four. [See the measurements and test conditions](edition/recovery/B64.md#two-30-minute-runs-on-the-same-muse).

</details>

**Learn the controls on your Muse** · Hold **✓ for 1.2 seconds**, turn the lower dial to **Button guide** and press it. Six short tips walk you through tuning, volume, favourites, settings and updates. [See the buttons](edition/docs/guide/b62/#controls) · [Watch the Wi-Fi update steps](https://apps.raspiaudio.com/MuseRadio/SqueezeliteEdition/buttons/index.html#update)

**Muse Radio ESP32-S3** · 8 MiB flash and 8 MiB PSRAM. Keep **Erase all** off to preserve compatible settings. The on-screen guide opens once after first Wi-Fi setup. Existing users can open it whenever they like.

> **[Play on two Muse Radios](#play-on-two-muse-radios) · Experimental** · Choose a second speaker on the playing Muse. Share the full mix or split left and right without a PIN or external server.

> **Amp mode reminder** · **After changing Amp mode**, use the **rear ON/OFF switch** to turn the Muse **OFF**, wait **5 seconds**, then turn it **ON** again. The screen shows this reminder for 12 seconds. The radio will not restart automatically. [Compare the three modes](#speaker-amplifier)

> **Smart Idle** · Stop a station, pause LMS or leave your PC silent. After 30 seconds the Muse can show a dim clock or go dark. Start playing again to wake the screen. [Set up Smart Idle](#smart-idle)

> **Station updates since B49** · FIP and France Musique try a second image size and the programme artwork when a cover is missing. A station card fills the gap when neither is available. The [station refresh](edition/recovery/B49-stations.md) repairs older links without moving your presets. [Read about migration](edition/recovery/B49.md)

> **Optional speaker calibration** · If the speaker sounds boomy, plug in both front microphones and try **Settings → Audio → Acoustic calibration**. Listen before you save. The test is optional and runs locally. [See the controls and measurements](edition/recovery/B48.md)

> **Sound profiles on the radio** · Choose **Settings → Audio → Sound profile** with the lower dial. Listen as you turn, then recall your own **Custom** curve. [See the controls](edition/recovery/B46.md)

> **Speaker tuning** · Balanced is the default for the built-in speakers. Try **Warm** for a softer sound or **Speech** for talk radio. [Choose a profile](edition/docs/acoustics/README.md) · [Read the release notes](edition/recovery/B45.md)

> **Since B44** · Sendspin buffers more audio and corrects small timing differences gradually. [See the Music Assistant playback tests](edition/recovery/B44.md)
>
> **Since B40** · [Choose your own startup picture](#customize-the-startup-screen) in **System → Startup image** over USB or Wi-Fi. Crop it in your browser and preview the result before saving.

> **Since B39** · Hold **✓ CHECK** for 1.2 seconds to open Settings. Sendspin sharing and Home Assistant shortcuts are now in **Actions**. If your radio still shows **B38**, keep holding CHECK for five seconds for Settings. On B38, release at two seconds for sharing, or after one second and before two for a shortcut.

## Start here

**First listen after installation**

1. On the QR screen, press the lower dial, pick a 2.4 GHz network and enter the password. Press **CHECK** to connect. You can also [use a phone or USB](#connect-to-wi-fi).
2. After the restart, tap **2** for France Culture on a factory setup. Turn the upper dial to set volume. Turn the lower dial to browse other stations and press it to play one.
3. Hold **CHECK** for 1.2 seconds to explore Settings. Try **Screen → Meters → Analog VU** or set an [alarm](#alarm-clock). Press **1** to leave Settings.

| I want to… | Go straight to |
| --- | --- |
| Listen for the first time | [Install](#install-b66) · [Connect to Wi-Fi](#connect-to-wi-fi) · [Save a station](#save-a-station-to-a-button) |
| Use the radio without a computer | [Buttons and dials](#front-panel) · [Settings](#settings-on-the-radio) · [Remote](#muse-infrared-remote) |
| Choose how to listen | [Sources and server requirements](#what-you-can-play) · [USB audio](#usb-speaker-and-microphone) · [AirPlay and Sendspin](#set-up-airplay-and-sendspin) · [LMS](#connect-lyrion-music-server) |
| Change the sound or screen | [EQ, loudness and volume](#volume-and-sound) · [Artwork and meters](#screen-and-meters) · [Source switching](#what-happens-when-someone-starts-streaming) |
| Use the clock | [Smart Idle](#smart-idle) · [Wake up to a station](#alarm-clock) · [Sleep timer](#sleep-timer) · [Home Assistant timers](#timers-messages-and-announcements) |
| Add voice or automation | [Local wake word](#local-wake-word) · [Home Assistant pairing](#connect-home-assistant) · [Voice commands](#talk-to-assist) · [Button automations](#home-assistant-shortcuts) · [Share an input](#sendspin-duplex) |
| Maintain or modify the radio | [USB and Wi-Fi settings](#which-interface-should-i-open) · [Updates](#updates-and-recovery) · [Troubleshooting](#troubleshooting) · [Build and simulator](#build-and-project-history) |

**Wi-Fi since B39** · The radio retries saved networks before opening setup. If it cannot connect, the [Wi-Fi message guide](edition/recovery/B39.md#if-wi-fi-fails) explains what to check. Try again before deleting a saved network.

**Since B38** · Review a future Wi-Fi update with a click, then confirm on the orange screen within 45 seconds. The volume dial postpones without muting. B38 also revises echo cancellation at 44.1 and 48 kHz. Quiet requests can still go unanswered over music. [Voice tests and limitations](edition/recovery/B38.md#on-device-results)

**Since B37** · [Confirm a wake word on the radio](#local-wake-word) to start listening, including during USB playback. The Muse remembers your choice after restart. A small microphone icon shows when detection is local or the microphone is in use. Stalled internet stations such as FIP now reconnect automatically.

> **Upgrading from B24 through B37?** Check [Settings → System](#updates-and-recovery) for the signed update. Installation waits for your approval. Hold the lower dial for 1.5 seconds, release and tap it again within 12 seconds to install B66. Confirm a wake word saved before B37 once on the radio.

## What you can play

| Source | What you need | Start listening |
| --- | --- | --- |
| **Internet radio** | 2.4 GHz Wi-Fi and Internet access | Press **1** for RFI, **2** for France Culture or **3** for FIP with factory presets. Turn the lower dial for more stations. |
| **USB Audio 2.0** | Computer and USB data cable | Choose **Muse Radio** as your output. The microphone and serial settings can work at the same time. |
| **AirPlay 1 or 2** | Compatible sender on the same network | Select the Muse in the sender’s audio output menu. Choose the receiver version in **Services**. |
| **Two Muse Radios** (experimental) | Two radios on B60 or later on the same Wi-Fi | [Share a station or USB audio](#play-on-two-muse-radios) from the first radio using **Settings → Multiroom**. |
| **Sendspin** | Music Assistant or another compatible Sendspin server | [Pair the Muse](#set-up-airplay-and-sendspin), select it as the destination and play a track or join a group. |
| **Squeezelite** | Lyrion Music Server on your network | Play a library track, playlist, podcast or radio service from LMS or the Muse browser. |

**Audio outputs** include the built-in speakers and the headphone jack. This ESP32-S3 build has no Bluetooth Classic audio receiver. See [formats and limits](#audio-support-and-beta-limits) before choosing a source for high-resolution music.

## LMS is optional

| On Muse Radio S3 | Standard Squeezelite | Muse Radio unified firmware |
| --- | --- | --- |
| Listen without LMS | ✓ AirPlay 1 | ✓ Internet radio, USB audio and AirPlay 1 or 2 |
| LMS library and multiroom | ✓ | ✓ Wi-Fi discovery and library browsing on the radio |
| Internet radio | Via LMS | ✓ Direct MP3 and AAC streams, 99 presets and 3 quick buttons |
| Sendspin | — | ✓ Music Assistant and experimental direct sharing between two Muse Radios |
| Audio outputs | ✓ Speakers and headphone jack | ✓ Speakers and headphone jack |
| USB audio | — | ✓ Stereo playback and mic over one cable |
| Volume control | Local dial | ✓ Dial and Windows volume stay in sync, including mute |
| Auto-return to radio or USB | — | ✓ Restores the source and volume when streaming stops |
| Color display | ✓ Configurable artwork and spectrum | ✓ Title, artist, 120 × 120 cover, spectrum or mono VU, elapsed time or LIVE |
| FLAC via LMS | 16-bit player | ✓ Up to 24-bit / 96 kHz with 32-bit processing |
| 10-band EQ and loudness | ✓ Up to 48 kHz | ✓ Up to 96 kHz, adjustable without LMS |
| Setup and diagnostics | ✓ Wi-Fi settings | ✓ Dial, QR or USB setup, local Wi-Fi controls and live audio diagnostics |

*Standard refers to the Muse Radio S3 build under [Legacy](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/MuseRadio/Squeezelite). Other [Squeezelite builds](https://github.com/sle118/squeezelite-esp32#performances) vary. Artwork depends on the source. USB shows PCM status.*

With Squeezelite enabled, the Muse looks for LMS over Wi-Fi in the background. You can listen to a station or use USB while it looks.

<a id="install-b31"></a>
<a id="install-b33"></a>
<a id="install-b35"></a>

<a id="install-b36"></a>

<a id="install-b37"></a>

## Customize the startup screen

Use your own logo or photo for the first two seconds after power-on.

1. With B40 or later installed, open [USB settings](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) in Chrome or Edge and select **Open settings over USB**, or visit the radio’s local Wi-Fi address.
2. Open **System → Startup image → Choose image**. Pick a JPEG, PNG or WebP.
3. Drag and zoom to frame your picture. **Fill** covers the screen. **Fit** keeps the entire picture with black margins. The browser automatically prepares a 320 × 240 JPEG of up to 48 KiB. Only that small file goes to the radio.
4. Choose **Save to radio**. Use **View saved** to check it, then restart when convenient. **Restore original logo** brings back the logo and version on the next boot.

![Startup image editor with a sample landscape](edition/docs/guide/b40/startup.png)

[See the result on the simulated display and read the B40 notes](edition/recovery/B40.md)

<a id="install-b43"></a>

<a id="install-b60"></a>

<a id="install-b62"></a>

<a id="install-b65"></a>

## Install B66

**Already have the firmware?** Start the Muse normally and use **Open settings over USB**. Changing a preset, connecting to Wi-Fi or pairing Home Assistant does not require another flash.

1. Back up your radio. Open the [USB installer in desktop Chrome](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) and check for **B66** above **Muse Radio unified firmware**. Connect a USB data cable.
2. Power the radio off. Use the tip of a plastic pen refill to gently hold the hidden **BOOT** button inside the headphone jack. Power on, then release the button. The installer shows the gesture.
3. Leave **Erase all** unchecked. Click **Install Muse Radio unified firmware** and choose the ESP32-S3 bootloader port. Wait for verification before disconnecting.
4. Restart normally. For USB settings, reconnect to the running **Muse Radio**. The serial port can change after flashing.

**Linux and Chrome.** If the port appears but will not open, close any serial monitor. Compare `ls -l /dev/ttyACM* /dev/ttyUSB*` before and after connecting. If the new port belongs to `dialout` and your account is missing from that group, the installer can copy `sudo usermod -aG dialout "$USER"` for you. Run it in your terminal, fully sign out and back in, then reopen Chrome. For other groups, see [Espressif’s serial port instructions](https://docs.espressif.com/projects/esp-idf/en/stable/esp32s3/get-started/establish-serial-connection.html#adding-user-to-dialout-or-uucp-on-linux).

> **Erase all permanently deletes presets, Wi-Fi networks, pairings and other settings.** The normal installer preserves compatible storage, including supported earlier layouts. An empty station store receives factory presets. If the installer reports an unknown layout, stop and check your backup before proceeding.

### Connect to Wi-Fi

Choose any of the three methods. To reopen setup, hold **✓ CHECK** for 1.2 seconds and choose **Connections → Wi-Fi portal**.

**On the radio** — From the QR screen, press the lower dial. Turn to highlight a network or character and press to select. Press **CHECK** to connect. The Muse saves a new network after it gets an IP address, then restarts.

| Start on the radio | Pick a network | Enter the password |
| --- | --- | --- |
| ![Press the lower dial beside the QR code](edition/docs/guide/b36/wifi-start.gif) | ![Choose a nearby Wi-Fi network](edition/docs/guide/b36/wifi-choose.gif) | ![Select letters, digits and symbols](edition/docs/guide/b36/wifi-type.gif) |

| Key | Network list | Password or hidden network name |
| --- | --- | --- |
| **1** | Return to the QR code | Go back or cancel a connection attempt |
| **2** | Scan again | Delete the last character |
| **3** | Enter a hidden network | Cycle lowercase, uppercase, numbers and symbols. Space is the first symbol. |
| **VOL** | | Hold to reveal the password, release to hide it |
| **CHECK** | Choose the highlighted network | Confirm the name or connect |

Unfinished input clears after three minutes of inactivity. Use USB or a phone for accented characters.

**From your computer** — Choose **Open settings over USB → Wi-Fi**. Pick a scanned network or enter a hidden SSID, type the password and click **Save network**. Use **Scan again** if needed. The eye button shows or hides your entry. **Quick Wi-Fi setup** offers a shorter Improv Serial path.

<details>
<summary>Show the USB Wi-Fi editor</summary>

![USB Wi-Fi tab showing a scanned example network, manual SSID, password visibility and Save network](edition/docs/guide/wifi-setup.png)

</details>

**From your phone** — Hold **CHECK** for 1.2 seconds, choose **Connections → Wi-Fi portal** and scan the QR code on **your Muse**. Join its temporary network. If the portal does not open, visit [192.168.4.1](http://192.168.4.1/) while connected to that network. Save your home network, then reconnect your phone to it.

<p align="center"><img src="edition/docs/guide/portal.png" width="320" alt="Example setup screen with a fictional MuseRadio-DEMO hotspot and QR code"></p>

*Example setup screen from the shared r35 interface. Each radio shows its own network name.*

## Which interface should I open?

| Where | How to open it | What it controls |
| --- | --- | --- |
| Radio | Hold **CHECK** for 1.2 seconds | [Local settings](#settings-on-the-radio), including alarm and sound |
| USB | [Configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) → **Open settings over USB** | **Wi-Fi** and **System**, including private Home Assistant key setup |
| Local Wi-Fi | Open `http://<radio-ip>/system` | **System** for presets, services, sound, display, alarm and remote learning |
| Advanced player | Open `http://<radio-ip>/advanced` | [Squeezelite diagnostics](#open-advanced-squeezelite-over-wi-fi) over Wi-Fi |
| LMS server | Usually `http://<server-ip>:9000/` | Library, queues, plugins and synchronized groups |

Find the radio’s IP under **Settings → About**. Replace the bracketed addresses with your own. The **Advanced Squeezelite** shortcut in the USB configurator opens a Wi-Fi page. Close Settings on the radio before saving display, source or alarm changes from a browser.

*Browser illustrations use sample settings. The setup screens and animations show example devices. Use the QR code, address and keys from your own Muse.*

## Front panel

![Muse Radio front view showing the volume and station dials, CHECK button and three preset buttons](edition/docs/guide/front.svg)

| On the playback screen | Tap or turn | Hold and release |
| --- | --- | --- |
| **VOL** · upper dial | Turn for volume. Press to mute or unmute. | With a wake word selected, hold **3 s** to toggle its microphone. Otherwise hold **1.2 s** for audio information. Release to confirm. |
| **Stations** · lower dial | On the playback screen, press to [stop or restart live radio](#stop-and-resume-internet-radio) or pause and resume LMS. Turn to browse, then press to select. | With Assist set up, hold until **MIC ON**, speak, then release to send. |
| **1 · 2 · 3** | Play a preset, including during USB playback. LMS and menus use their own key labels. | While listening to Internet radio, hold **2 s** and release to save the current station in that slot. |
| **✓ CHECK** | [Cycle available sources](#choose-a-source-with-check). USB requires a connected computer and Squeezelite requires LMS. | **1.2 s** opens Settings. Keep holding until the menu appears. |

When the screen is off, the first press wakes it. During a call to Assist, tap **CHECK** to cancel. During live sharing, tap it to stop sharing. When an alarm rings, **1** snoozes and **3** or **CHECK** stops it.

## Settings on the radio

### Button guide

<img src="edition/docs/guide/b61/button-guide.gif" width="320" alt="The six simulated Muse screens highlight the lower dial, volume, presets, CHECK and both Wi-Fi update prompts.">

The guide opens once after a new radio completes its first Wi-Fi setup. On a radio with saved networks, **hold ✓ for Settings → Button guide** at the end of the list. Turn the lower dial to browse, or press it for the next tip. **2** also advances, **3** goes back, and **1** or **✓** exits. The guide closes after one minute without input. The coloured examples are practice screens. They cannot install firmware.

### Using Settings

![Settings on the simulated Muse](edition/docs/guide/b35/settings.png) ![Connections on the simulated Muse](edition/docs/guide/b35/connections.png)

Hold **CHECK** for 1.2 seconds. Turn the lower dial to move and press it to select. **1** exits, **2** selects and **3** goes back. Tap **CHECK** to leave. Select a value, turn the dial to change it and press again to keep it. The menu closes after 30 seconds without input.

| Menu | What you can change |
| --- | --- |
| **Connections** | Check Home Assistant and Sendspin status or open the [Wi-Fi setup portal](#connect-to-wi-fi) for dial or phone setup |
| **Screen** | Colour, brightness, [Smart Idle](#smart-idle), battery and USB timeouts, clock, time zone and Spectrum or Analog VU |
| **Sources** | Choose Radio, USB audio (when connected), Squeezelite or Last used at start-up. Optionally return to radio when LMS, AirPlay or Sendspin stops, or when the USB cable is pulled. Enable Source fade for softer transitions. |
| **Sleep timer** | Mute and turn the screen off after 15 to 90 minutes |
| **Audio** | Amp mode, sound profile, equalizer, loudness, ten band gains and diagnostics |
| **Voice** | Confirm a wake word to enable local detection. Choose Off to disable it. The Muse remembers both choices. You can also adjust sensitivity, conversation mode and the wake sound here. |
| **System** | Check for updates, restart, forget Wi-Fi. Press twice to confirm. |
| **About** | Firmware, IP address, Wi-Fi, battery, memory, CPU frequency, uptime and LMS server |
| **Alarm clock** | Schedule a station or chime, choose the volume and set fade-in and snooze |
| **Actions** | Open the Sendspin input chooser or trigger a Home Assistant shortcut (1, 2, 3 or CHECK) |

### Screen and meters

Choose **Screen → Meters** on the radio or **System → Display & sources** in a browser. **Spectrum** shows animated frequency bands. **Analog VU** combines the power of both channels into one needle. Playback remains stereo. Neither visualization changes the sound.

| Station and spectrum | Analog VU | Screen options |
| --- | --- | --- |
| ![Radio playback with artwork and station](edition/docs/guide/b35/playback.png) | ![One needle beside the cover](edition/docs/guide/b36/vu.png) | ![Choosing the meter](edition/docs/guide/b36/meters.png) |

Choose from eight colours and five brightness levels. Check **Time zone** before using the clock or alarm.

#### Smart Idle

<p align="center">
  <img src="edition/docs/guide/b50/smart-idle.png" width="320" alt="Screen settings with When playback stops selected and Clock when off set to On">
</p>

Want a bedside clock when the music stops? Hold **CHECK** for 1.2 seconds. Open **Screen → Idle mode**, choose **When playback stops**, then set **Clock when off** to **On**. In the Wi-Fi and USB configurators, open **System → Display & sources**, choose the same mode, select **When idle → Dim clock** and save.

| Idle mode | What happens |
|---|---|
| After inactivity (default) | The existing USB power and battery timeouts still apply, even during playback. Choose 15 seconds to five minutes or **Never** for each. |
| When playback stops | After 30 seconds of pause, stop or USB silence, the screen shows a dim clock or goes black. Playback wakes it automatically. If another source resumes immediately, its playing screen stays visible. |
| Always on | Keeps the screen lit. An explicit sleep timer still works. |

**Try it on USB.** Pause the music on your PC and leave the cable connected. After 30 seconds without sound or a button press, check for the clock. Resume the track to bring back the playback screen. Muting the Muse alone keeps the screen awake if the PC still sends music. If the PC itself sends silence, the radio treats it as a pause.

[Smart Idle setup, limits and tests](edition/recovery/B50.md)

The Muse keeps the station name visible and scrolls track information separately. AirPlay, Sendspin and LMS can supply titles, artists and artwork. Timed tracks show elapsed time, live streams can show **LIVE**. The display accepts JPEG and PNG artwork within memory limits and uses a source icon when no image is available. USB audio shows PCM status because the PC does not send song metadata through standard USB audio.

### Save a station to a button

**On the radio** — Start the station, hold **1**, **2** or **3** for at least two seconds and release. Look for the orange confirmation. This replaces the selected slot. To recall it later, tap the key.

1. Open **System → Radio Settings** over USB or Wi-Fi. Click **3** to edit the third button.
2. Search for **FIP**, optionally filter by **Theme**, then select **FIP Jazz** in the local catalog.
3. Click **Put selected radio in preset**. Press **3** on the Muse to listen. To restore FIP, repeat with **FIP - Music (FR)**.

For a station outside the catalog, use **Manual radio**. Choose a slot from **1 to 99**, enter a name and a direct stream URL, then click **Save manual radio**. Open **All presets** to review the list. The lower dial reaches slots beyond the three front buttons.

<details>
<summary>Show the station search and preset buttons</summary>

![Radio Settings with button 3 selected and the FIP family of stations listed](edition/docs/guide/presets.png)

</details>

**Search the online directory** — Open **System → Radio Settings → Find stations with Radio Browser**. Enter a country code such as `FR`, a genre such as `jazz` or a language. Click **Search stations → Use this stream**. Check the URL and preset number, then click **Save manual radio**. Search and preview leave your presets unchanged. Your browser needs Internet access and the USB configurator asks before sending the filters.

<p align="center"><img src="edition/docs/guide/b36/station-search.png" width="560" alt="Radio Browser search filtered by country, genre and language"></p>

Use a direct MP3 or AAC stream URL. A station homepage usually points to a web player. Under **All presets**, **Clear** removes a single entry. **Restore default presets** replaces the station list. Changing a local preset does not edit your LMS favorites.

## Alarm clock

**Example** — Wake up to preset 3 at 07:15 on weekdays, reaching volume 34 over 30 seconds.

1. Hold **CHECK** for 1.2 seconds. Set **Screen → Time zone** and confirm the clock is correct.
2. Open **Alarm clock**. Set **Hour** to 07, **Minute** to 15, **Repeat** to **Mon–Fri** and **Sound** to **Preset 3**.
3. Set the target volume to **34**, **Fade in** to **30 seconds** and **Snooze** to **9 minutes**. Set **Alarm** to **On** last.
4. Alternatively, open **System → Display & sources** over USB or Wi-Fi. Set the same values and click **Save display, sources and alarm**.

| On the radio | In the browser |
| --- | --- |
| ![Alarm settings on the front panel](edition/docs/guide/b36/alarm.png) | ![Weekday alarm configuration in System](edition/docs/guide/b36/clock-web.png) |

One recurring schedule supports **Daily**, **Mon–Fri** or **Sat–Sun**. Choose a station from 1–99 or the local two-note chime. Alarm volume is independent of playback mute. Fade-in can be off, 10, 30, 60 or 120 seconds. Snooze can be 5, 9, 10 or 15 minutes.

- Press **1** to snooze. Press **3** to stop this occurrence or cancel a pending snooze. **CHECK** also stops ringing. The browser has **Snooze** and **Stop alarm**. The alarm stops automatically after 30 minutes.
- A missing preset, lost Wi-Fi, eight seconds without startup audio or three seconds of signal loss during playback can trigger the backup chime. Extended digital silence can also trigger it.
- **Leave the radio powered.** It needs network time after a cold start. A powered Muse can keep time during a network outage. Power loss cancels a snooze. A switched-off radio cannot wake itself.

### Sleep timer

Choose **Settings → Sleep timer** or use **System → Display & sources**. After 15, 30, 45, 60 or 90 minutes, the Muse mutes playback and blanks the screen. Choose **Off** to cancel. This timer runs on the radio independently of the alarm and [Home Assistant timers](#timers-messages-and-announcements).

## Listening and streaming

### Choose a source with CHECK

From Radio, tap **✓ CHECK** once per step. A computer counts as connected when it recognises the Muse over USB.

| Connected to the Muse | What each tap selects |
| --- | --- |
| Battery or charger only, no LMS | Stay on Radio |
| LMS only | Squeezelite → Radio |
| Computer only | USB audio → Radio |
| Computer and LMS | USB audio → Squeezelite → Radio |

On **Squeezelite**, turn the **lower dial** to [browse your music](#browse-lms-on-the-radio). A preset button takes you straight back to a station from USB.

### What happens when someone starts streaming?

Start with a station or USB audio. When a network player takes over, **Stop** on the sender returns the Muse to the previous local source and volume. **Pause** in LMS keeps that player selected. Tap **CHECK** during an incoming stream to return locally. If several network players compete, the priority is **AirPlay → Sendspin → LMS**. A displaced network track is discarded.

- **Start-up source** is under **Settings → Sources** on the Muse and **System → Display & sources** in the USB and Wi-Fi settings. USB audio appears when a computer recognises the radio. An unplugged Muse keeps a saved USB preference for the next connected start.
- **Return to radio** on the Muse corresponds to **After playback** in System. Choose **Restore previous source** or **Radio when USB is idle**. A silent PC can leave USB selected. A PC can keep its stream open while sending digital silence. [Smart Idle](#smart-idle) can still dim the screen without switching sources.
- **Source fade** softens a requested change by fading down the old program where possible and fading in the new PCM over 50 ms. The sources do not overlap. A new network stream can still take time to buffer.

### USB speaker and microphone

Connect a USB data cable and start normally. Select **Muse Radio** under the computer’s sound output, then select its microphone as input if needed. The USB speaker, microphone and serial configuration share the cable. No companion app is required. In Windows, select the current device entries after an upgrade.

Tap **CHECK** to select USB even when the computer is quiet. Press a preset to hear a station without unplugging the cable. The USB speaker accepts stereo 16-bit PCM at 44.1 kHz. The [LMS high-resolution path](#audio-support-and-beta-limits) has different limits.

### Set up AirPlay and Sendspin

**AirPlay** — In **System → Services**, check **Enable AirPlay 2** for AirPlay 2 or clear it for legacy AirPlay. Click **Save AirPlay settings** and restart the radio. On a sender connected to the same network, open the AirPlay output list and select the Muse. To hear the previous source again, stop streaming from the sender.

**Sendspin with Music Assistant**

1. On the Muse’s Wi-Fi or USB page, open **System → Services**. Enable **Sendspin** and choose a unique player name. If you made changes, click **Save Sendspin settings** and restart the radio.
2. On the same network, open **Settings → Players** in Music Assistant. Select the Muse, choose **Configure player** or **Reconfigure player** and select **Sendspin** if prompted. Choose **Pair device**. If an old dialog is still open after an update, cancel it and start again.
3. At **Enter pairing code**, type all six digits shown on that Muse, including any leading zero. The display wakes automatically. In Settings, look for **Sendspin PIN** at the top. Only enter the code if you started the request.
4. The code clears when pairing finishes, is cancelled or expires. Look for **Paired and connected** under **Sendspin status**. Select the Muse as the destination in Music Assistant and play a track.

| While listening | With Settings open |
| --- | --- |
| ![Six-digit pairing card over playback](edition/docs/guide/b59-sendspin.png) | ![PIN in the Settings header](edition/docs/guide/b59-sendspin-menu.png) |

*Expired examples from two separate tests on an emulated display. Use the code on your own radio.*

**If asked for a token**, choose **Show pairing token** in Sendspin settings. Keep it private. **Forget pairings** removes authorizations on restart. Leave existing pairings intact when updating.

To play on two speakers directly, use [Multiroom](#play-on-two-muse-radios). For an Assist voice satellite, use the [ESPHome key](#connect-home-assistant). [Sendspin setup](https://www.music-assistant.io/player-support/sendspin/) · [B59 test report](edition/recovery/B59-TESTS.md)

<details>
<summary>Show the AirPlay and Sendspin controls</summary>

![Services panel with AirPlay 2, Sendspin, pairing controls and Restart radio](edition/docs/guide/services.png)

</details>

### Play on two Muse Radios

**Experimental since B60** · Share an internet station or USB speaker audio over the same trusted Wi-Fi. Only the sender needs the station URL or a connection to the computer. Each Muse starts independently.

1. Update both radios to B66 and turn both volumes down. Start playback on the first Muse.
2. Hold **✓** on the first Muse until Settings opens. Use the lower dial to open **Multiroom → Share with...** and choose the other Muse. The listener joins without a code or a click. If you have several speakers, match the short name at the top of the other Muse’s Multiroom menu.
3. Tap **✓** to leave the menu. To end playback together, open **Multiroom** and choose **Stop sharing** or **Leave group**. **Each volume is independent. Muting the sender can leave the other speaker playing.**

Click **This / other** on the sender before or during sharing to switch between these settings.

| Setting | This Muse | Other Muse |
| --- | --- | --- |
| Mono / Mono (default) | Full mix | Full mix |
| Left / Right | Left channel | Right channel |
| Right / Left | Right channel | Left channel |

**Auto discovery is on by default.** A compatible sender on the same local network can request playback. To opt out, end any session and set **Settings → Multiroom → Auto discovery → Off** on the receiving Muse. The discovery and stereo choices survive a restart. Solo playback keeps the usual mix.

**Speaker missing?** Check Sendspin under **System → Services** on the receiver, pause active Sendspin playback and check that Wi-Fi client isolation is off. Music Assistant can stay connected while idle. Its own [pairing code](#set-up-airplay-and-sendspin) still works. For an older radio, open **Multiroom → Manual pairing** on B60 or later, then follow the [Create group and Join group guide](edition/recovery/B57-MULTIROOM.md).

The wake word pauses on the sender and resumes afterwards if enabled. Microphone and Assist audio stay out of the group. Sharing buffers about 1.2 seconds of stereo PCM at 44.1 or 48 kHz. Changing sources or sample rates can end the session. See the [B60 guide and tests](edition/recovery/B60.md).

<details>
<summary>Pair manually from USB or the local web interface</summary>

On the receiving Muse, open **System → Services**, select **Show pairing token** and note its IPv4 address. Keep the token private. On the sending Muse, open **System → Services → Play on two Muse Radios**, enter the address and first-use token, then select **Play together**. For a remembered pair, leave the token blank.

</details>

[B58 Multiroom tests](edition/recovery/B58-TESTS.md) · [B57 Multiroom guide](edition/recovery/B57-MULTIROOM.md) · [B58 release notes](edition/recovery/B58.md)

### Sendspin Duplex

Share **one live input** from the Muse to another speaker while keeping the receiver available. This requires a paired Sendspin server supporting live sources. For ordinary voice commands, leave sharing off.

1. Check **System → Services → Sendspin Duplex** for **Off · ready**. Hold **CHECK** for 1.2 seconds and choose **Actions → Sendspin share**.
2. Within 12 seconds, press **1** to send the PC audio arriving over USB, **2** to share the microphone or **3** to cancel.
3. In Music Assistant, pick another destination and play the Muse input under **Live sources**. Orange means armed. Red **LIVE USB** or **LIVE MIC** indicates transmission. Confirm sound at the destination.
4. Tap **CHECK** or click **Stop sharing** in System. Starting again requires another physical selection.

> **Local mute does not mute a shared input.** PC notifications can be transmitted too. Keep this Muse out of the receiving group to avoid feedback. Only the chosen USB or microphone input is sent. [Duplex guide and test limits](edition/recovery/DUPLEX.md)

### Connect Lyrion Music Server

1. Connect the Muse to the same local network as your LMS server. Open **System → Squeezelite / LMS**.
2. Check **Enable Squeezelite** and choose a recognizable player name. Leave **Lyrion Music Server** empty for discovery, or type the server hostname or IPv4 address.
3. Click **Save player settings**, then **Restart radio**. Reopen System and look for **Connected** and **Active server**.
4. Open the address shown under **Active server** in a browser. In LMS, choose your player and play an album. Stop the track to return to USB or radio.

![USB System tab with Squeezelite enabled, Muse Radio connected to a sample LMS server and the Advanced Squeezelite link](edition/docs/guide/usb-settings.png)

**Waiting for LMS** is expected if you have no server running. The other sources remain usable. You can disable Squeezelite and restart if you prefer.

## Browse LMS on the radio

**Enter** · [Connect to LMS](#connect-lyrion-music-server). From Radio, tap **✓ CHECK** once to reach **Squeezelite**. With a USB computer connected, tap twice to go through USB audio first. From USB, tap once. Turn the **lower dial** to open the menu. If LMS is already playing, just turn the lower dial.

![Simulated home menu with Artists selected and a scrolling artist list](edition/docs/muse-edition/browser-beta21.png)

*Simulated menu area. The home screen is on the left and a sample artist list is on the right.*

| While the menu is open | What happens |
| --- | --- |
| Turn the lower dial | Move the highlight |
| Press the lower dial | Open a folder, play a track or select **Play all** |
| **1** | Return to the top menu |
| **2** | Close the menu and show **Now Playing**. Music keeps playing. |
| **3** | Go back one level |
| **✓ CHECK** · short press | Leave the selected Squeezelite mode and return to Internet radio |

**Try it** · Choose **Artists**, press the dial, pick an artist, then an album and a track. Press **2** to see the artwork. Press the lower dial to pause or resume, or the upper dial to mute. Turn the lower dial to browse again.

After 30 seconds without input, the menu closes and playback continues. Outside the menu, on the Squeezelite page, **1** opens the menu and **2** and **3** skip to the previous and next track. Elsewhere they recall stations. If LMS disconnects, the menu closes and **CHECK** skips Squeezelite. Leave Squeezelite with **CHECK** and return later to resume the song.

The browser also includes playlists, favorites and podcasts when the server provides them. LMS controls the queue and synchronized groups. A direct radio preset and an LMS favorite can point to different streams. For an old RFI entry, see [RFI on Lyrion Music Server](#rfi-on-lyrion-music-server).

## Volume and sound

<img align="right" width="30%" src="edition/docs/guide/usb-audio.png" alt="Emulated USB playback at 44.1 kHz">

**Volume and mute** — Turn **VOL** for level and tap to mute or restore. In USB playback, the dial and Windows device volume follow each other, including mute. Individual application mixers and microphone gain are independent.

**Low-volume control** — On the shared 0–100 scale, zero mutes, steps 1–94 use 0.5 dB increments. The final six use 1.5 dB before any Balanced level correction. AirPlay and Sendspin start at the lower of the local and incoming levels. Stopping a network stream restores the previous local volume.

<a id="speaker-amplifier"></a>

**Speaker amplifier** · Turn the volume down first. Hold **✓** for 1.2 seconds, open **Audio → Amp mode**, press the lower dial, turn it and press again to save. Press **✓** while editing to cancel. Over USB or Wi-Fi, close Settings on the radio and use **System → Audio → Amp mode → Save amp mode**.

**After changing Amp mode**, use the **rear ON/OFF switch** to turn the Muse **OFF**, wait **5 seconds**, then turn it **ON** again. The screen shows this reminder for 12 seconds. The radio will not restart automatically.

- **Class D** · The default and the loudest option. At maximum volume on battery, the Muse may restart.
- **Class AB** (experimental) · Quieter. Try it for a smoother sound. A sound quality improvement is not guaranteed.
- **Class D + limiter** (experimental) · Asks the built-in limiter to reduce clipping on loud peaks. It can lower the volume.

The radio saves your choice but cannot verify that the amplifier switched modes. The limiter does not guarantee protection against clipping or restarts. If the sound is weak or distorted, turn the volume down, select **Class D** and repeat the power cycle.

**LMS volume in [B51](edition/recovery/B51.md)** — With variable volume enabled in Lyrion, the Muse follows the player slider from the first song. Turn **VOL** to adjust the same slider. Increases ramp up and reductions take effect immediately. A local mute stays in place until you move the slider to a different level or turn the dial. With fixed output, use **VOL** on the Muse.

**Ten-band EQ** — Adjust the bands in **Settings → Audio** on the radio. In a browser, open **System → Audio**. Check **Enable 10-band equalizer**. Drag the points from 31 Hz through 16 kHz, use **− / +** for 1 dB steps or type a value from −12 to +12 dB. Choose **Save sound settings**. To return to flat, choose **Reset bands** and save.

**On the radio** — Hold **✓** for 1.2 seconds. Press the lower dial to open **Audio**, then press it on **Sound profile**. Turn to hear **Balanced**, **Warm**, **Speech** or **Flat**. Press to keep the selection or wait 750 ms. Edit a band to make your own curve. **Custom** lets you recall the last personal curve after trying another profile. [See the menu and how to bypass EQ](edition/recovery/B46.md)

**Optional speaker calibration** · Fit both front microphones, unplug headphones and play a station at volume 20–45 with Balanced, Warm, Speech or your own EQ. Close any USB microphone or voice session. Go to **Settings → Audio → Acoustic calibration** and choose **Start test**. Stay quiet for 6.4 seconds. The radio checks both microphones at two levels and can reduce excess near 250 and 500 Hz by up to 3 dB in total.

<p align="center">
  <img src="edition/docs/guide/b48/acoustic.png" width="44%" alt="Start the local test with two microphones">
  <img src="edition/docs/guide/b48/review.png" width="44%" alt="Example of Compare, Apply and save, and Discard">
</p>

The second screen shows example values. Use **Compare** to switch between the two sounds. Choose **Apply and save** to keep a correction or **Discard** to leave your sound alone. Unplug the microphones afterwards if you like. **Remove correction** clears it. Flat bypasses it and headphones stay stereo. Inconclusive measurements leave your saved settings alone. The test uses no server and stores no audio. [How it works, what we measured and the limits of measuring at the speaker](edition/recovery/B48.md)

**Listening profiles in the browser** — Open **System → Audio** over Wi-Fi or USB, select **Balanced**, **Warm** or **Speech**, then click **Save sound settings**. Balanced is the default on new installations and replaces the old all-zero, EQ-off, loudness-off default. Existing custom bands and loudness choices are kept. To bypass the filters, clear both checkboxes and save. The radio remembers that choice.

Balanced restores 4 dB of level on the built-in speakers at volume 1–94 to offset the filter’s headroom. It tapers to zero extra gain at 100. Mute and the previous maximum stay unchanged. Editing a band or enabling loudness removes the automatic level correction. [Compare the measured curves, download REW data and see the controls](edition/docs/acoustics/README.md).

**Loudness compensation** is a separate control. Positive EQ gains reserve headroom to reduce clipping. The display curve shows your settings. The DSP supports 44.1, 48, 88.2 and 96 kHz.

<details>
<summary>See the graphic equalizer in System</summary>

![Example ten-band curve with the 500 Hz band selected](edition/docs/guide/b31/sound.png)

</details>

## Stop and resume Internet Radio

On the **Internet Radio** playback screen, **press the lower dial once without turning it**. **STOPPED** appears, the connection closes and the station name stays visible. Press again to rejoin the broadcast at the current live point. Your preset and volume stay the same.

If you only want silence, press **VOL**. **MUTED** means the station is still streaming, so the spectrum can keep moving. Stopping and restarting a muted station preserves mute. Press **VOL** again to hear it.

- If a station list is open, a click selects the highlighted station. Let the list close before using the dial to stop playback. If an update prompt is visible, [follow the prompt](#updates-and-recovery) first.
- On the remote, **hold OK for about a second and release** to stop or restart live radio. A short press still opens audio information.

- To use a single tap on a spare key, learn **Radio stop / resume** in **System → Infrared remote**. The previous 11 assignments stay in place.
- In Home Assistant, open the Muse device after ESPHome reconnects. Press **Radio stop** or **Radio resume**. Both controls leave other sources alone.
- If a cover is slow to appear, open **Audio diagnostics**. B41 loads LMS titles first and retries artwork when memory allows. Thanks to [maito78](https://github.com/RASPIAUDIO/MuseRadio-DEMO/pull/6), the first preset press after leaving diagnostics reaches the station selector.

[Illustrated guide, automation examples and memory readings](edition/recovery/B41.md)

## Muse infrared remote

Point the supplied remote at the radio. No pairing is needed.

To customize it, open **System → Infrared remote**, select an action and click **Learn**. Press a compatible NEC key within 12 seconds, then click **Save key** within one minute of starting the process. Use **Clear selected** to remove a mapping or **Restore defaults** to erase all learned keys. Unmapped keys keep their original functions. For updates, use the lower dial or the original, unmodified OK key. [Remap or restore keys](edition/recovery/B33.md#learn-an-infrared-key).

| Key | Playback | LMS browser |
| --- | --- | --- |
| **VOL + / −** | Adjust the volume. Hold to repeat. | Same |
| **Mute** | Mute or restore the volume once per press | Same |
| **← / ↑** or **→ / ↓** | Browse saved stations. Hold to scroll. | Previous or next row |
| **Hold OK, then release** | Stop or resume the live Internet Radio stream after about one second | Menu and update controls take priority |
| **OK** | Play the highlighted station. Otherwise toggle audio info, or play/pause on the LMS playback screen. | Open or select the highlighted row |
| **Back** | Cancel station selection or close audio info | Go back one level |
| **Home** | Same as a short CHECK press, including returning from AirPlay or Sendspin | Jump to the top menu |
| **Heart** | Cycle through presets 1, 2 and 3, skipping empty slots | Return to Now Playing |

The trash button never deletes stations. Use the front panel to open the setup portal.

On **B38 and later**, press **OK** once to review an update. Wait for orange, then press **OK** again to install or **Back** to postpone.

On **Recovery B with B26 through B37 installed**, hold **OK** for about two seconds when an update is offered, then release. Wait for the confirmation screen. Tap **OK** again to install, or press **Back** to postpone. B24 and B25 still need the front-panel dials to approve their next update.

## Local wake word

![Playback icons for local wake detection and active microphone use](edition/docs/guide/b37/microphone.png)

**On the radio**, hold **CHECK** for 1.2 seconds, open **Voice → Wake word**, press the lower dial to edit, turn it and press it to confirm. Tap **CHECK** to return to playback. Detection starts automatically and survives a restart. Confirming the same word works too, including a word saved with older firmware. Choose **Off** to forget the word. Holding **VOL** for three seconds toggles listening without changing the word and saves that choice.

The microphone with two turquoise arrows indicates local detection. A red microphone indicates Sendspin microphone sharing, a recent audio transmission to Assist or a USB host using the microphone. USB speaker playback alone does not require the red microphone. Saving the wake word form over Wi-Fi or USB requires a new local confirmation.

**[Wake sound from B65](edition/recovery/VOICE.md#b65--hear-when-to-speak)** · Say your wake word and listen for a short tone when **MIC ON** appears. You can start speaking immediately. If Assist asks a follow-up question, wait for the next tone. To silence it, choose **Settings → Voice → Wake sound → Off** or untick **Wake sound** under **System → Services → Hands-free voice** over Wi-Fi or USB. That switch saves immediately and leaves the microphone setting alone.

![B65 Voice menu with Wake sound enabled for Hey Jarvis](edition/docs/guide/b65/wake-sound.png)

**Try a voice shortcut without a home server.** Connect a compatible microphone to the Muse. The radio runs microWakeWord locally with one selected phrase at a time.

1. Open **System → Services → Hands-free voice** over USB or Wi-Fi. Select **Okay Nabu**, **Hey Mycroft** or **Hey Jarvis**.
2. Choose **When heard → Play preset 3**. Leave **Say “Stop”** off for this first test. Click **Save voice settings**.
3. Return to the playback screen. Hold the upper **VOL** dial for **three seconds** and release. Look for **Local wake mic ON**. Say the selected phrase to start the station.
4. Hold **VOL** for three seconds again to disarm. To clear the selection, choose **Wake word → Off** and save.

| Voice setting | How to use it |
| --- | --- |
| **When heard** | Play preset 1, 2 or 3, pause or silence playback, or send a request to [Home Assistant](#connect-home-assistant). |
| **Sensitivity** | Start with **Standard**. Try **More sensitive** or **Most sensitive** for quiet voices. Check for false triggers from music or TV. |
| **Say “Stop”** | Off, during a hands-free Assist exchange, or also during playback. Stop cancels a spoken reply, pauses LMS or a supported Sendspin group, stops live radio until unmute, or silences other sources locally. |
| **Echo cancellation** | Helps the local detector hear you over the speaker. If music masks the phrase, reduce playback volume or move the microphone closer. |
| **Voice menu on the radio** | Check microphone status and adjust the word, sensitivity, conversation mode or wake sound. Use System for the trigger action and verification options. |

| Choose sensitivity | Optional Assist verification |
| --- | --- |
| ![Three sensitivity settings](edition/docs/guide/b31/sensitivity.png) | ![Verification ready and wake microphone armed](edition/docs/guide/b31/verify.png) |

**Privacy** — Local detection and local shortcuts keep ambient audio on the radio. An Assist request sends voice audio after activation. Optional wake verification adds up to 1.5 seconds of preceding audio. USB microphone capture and live input sharing are separate. Check the computer and the sharing banner before assuming all microphone use has stopped.

## Connect Home Assistant

The Muse can act as an encrypted ESPHome voice satellite and receive messages without changing firmware. **Music Assistant** is a separate service. You can try timers and messages before pairing a music player.

| Credential | Where to get it | Where it goes |
| --- | --- | --- |
| **ESPHome encryption key** | **System → Services → Home Assistant → Enable / show key** over USB | Home Assistant’s **ESPHome** integration |
| **Sendspin pairing code** | Six digits displayed on your Muse | Music Assistant → Enter pairing code |
| **Sendspin pairing token** | **System → Services → Sendspin → Show pairing token** | Only if the server specifically requests a token |

![Two separate pairing flows for Home Assistant and Music Assistant](edition/docs/guide/voice-keys.svg)

1. Start the radio normally and choose **Open settings over USB**. Click **Enable / show key**, copy the key within one minute and note the radio’s IP. Click **Restart radio**.
2. In Home Assistant, choose **Settings → Devices & services → Add integration → ESPHome**. Select the discovered Muse or enter its IP and port **6053**. Paste the encryption key.
3. For voice, select a preferred Assist pipeline with speech recognition and speech output. Check that the Muse shows **Connected**. You can choose a conversation agent in Home Assistant.
4. To remove the link, choose **Forget key and HA shortcuts** over USB, then restart. This clears the Home Assistant bindings and keeps radio presets, Wi-Fi and Sendspin pairings.

Keep both credentials private. No Home Assistant long-lived access token or AI provider key is needed on the radio. [Detailed pairing instructions](edition/recovery/HOME_ASSISTANT.md#connect)

### Talk to Assist

**Push-to-talk** — From a normal playback screen, hold the lower station dial for about 0.4 seconds. Wait for **MIC ON**, ask “What time is it?” and release to send. Keep the question under 15 seconds. Tap **CHECK** to cancel. Playback is silenced for the exchange and resumes if the source has not changed. Push-to-talk is single-turn.

[![Hold the lower station dial to talk and release to send](edition/docs/guide/voice-dial.svg)](edition/recovery/VOICE.md)

**Hands-free** — Select a [local wake word](#local-wake-word) and **When heard → Ask Home Assistant**. Save, arm with **VOL**, say the phrase and wait for **MIC ON**. The screen can show what Assist heard and its reply.

**Optional wake verification** — If your Home Assistant offers **Next-generation voice** under **Settings → System → Labs**, enable it and wait for Voice Support. Enable **Verify wake word with Home Assistant (preview)** on the Muse, save and rearm. Once **Home Assistant verification ready** appears, try saying “Okay Nabu, set a timer for eight minutes” in one breath.

**Continuous conversation** — Enable this option in hands-free settings, save and rearm. When Assist explicitly asks a follow-up, wait for **MIC ON** and answer without repeating the wake word. The default is off. Up to three follow-ups are supported if the agent requests them. Tap **CHECK** to end the exchange.

<p align="center">
  <img src="edition/docs/guide/b33/question.png" width="270" alt="You ask to play a station">
  <img src="edition/docs/guide/b33/reply-screen.png" width="270" alt="Assist asks which station">
  <img src="edition/docs/guide/b33/listen.png" width="270" alt="MIC ON invites an answer">
</p>

### Play a station by voice

First verify [Sendspin playback](#set-up-airplay-and-sendspin) in Music Assistant. Add FIP to its library and copy the Muse’s **Music Assistant** media player entity ID. Adapt the [English FIP automation](edition/recovery/fip-assist-en.yaml) with your station URI and player ID. Save it in Home Assistant, try “French music please” in Assist, then try it on the radio. This example replaces the selected player’s queue.

[Illustrated voice walkthrough](edition/recovery/VOICE.md#ask-home-assistant-to-play-fip-with-the-station-dial) · [Conversation tests](edition/recovery/B34.md#physical-results-on-the-office-muse-radio)

### Home Assistant shortcuts

Open **Settings → Actions** and select **HA shortcut 1**, **2**, **3** or **CHECK** with the lower dial. Home Assistant receives the same four `hold` events as before, so existing automations can keep their triggers.

- **Run an automation** — Use the corresponding event entity, such as **Shortcut 2**, as a state-change trigger. Leave its station field empty. For example, use the button to activate an evening scene.
- **Start a Music Assistant station directly** — Set the **Music Assistant player** entity and the relevant **Station 1–4** URI on the ESPHome device. **CHECK** uses slot 4. Enable **Allow the device to perform Home Assistant actions** for this path. Assign each action once to avoid duplicate playback.

### Timers, messages and announcements

| Goal | What to do | What happens |
| --- | --- | --- |
| **Kitchen timer** | Ask Assist to set a timer for eight minutes. | Home Assistant manages the timer. The display shows time left, an elapsed-time bar and **+1** for an additional timer. Amber indicates pause. Green and a chime signal completion if connected and audible. |
| **Silent message** | Use `text.set_value` on the Muse’s **Display message** entity. | The footer temporarily replaces the timer. Playback and countdown continue. An empty value dismisses the note. No microphone is needed. |
| **Spoken announcement** | Use `assist_satellite.announce` with the Muse satellite and your message. | Music fades down, the message plays, then the previous level returns. Optional pre-announcement plays a chime. |

<p align="center">
  <img src="edition/docs/guide/b32/before.png" width="270" alt="Pasta with 31 seconds left">
  <img src="edition/docs/guide/b32/message.png" width="270" alt="Door open temporarily replaces the timer">
  <img src="edition/docs/guide/b32/after.png" width="270" alt="Pasta with 23 seconds left and a longer progress bar">
</p>

*Simulator example. “Door open” appears over a running pasta timer. The timer continues and reappears with the correct remaining time.*

<details>
<summary>Try a silent notification from Home Assistant</summary>

Replace the example entity ID with the **Display message** entity on your Muse. Run this in the Home Assistant Actions editor.

```yaml
action: text.set_value
target:
  entity_id: text.muse_radio_display_message
data:
  value: "Door open"
```

</details>

For spoken announcements, use a reachable local Home Assistant URL. The Muse accepts short PCM16 WAV or MP3 clips from the paired host up to 1 MiB and 30 seconds. Sharing or an active voice session can block announcements.

[Message examples](edition/recovery/MESSAGES.md) · [Announcements and timer examples](edition/recovery/B31.md#examples-for-home-assistant)

## Updates and recovery

**Install B66 over Wi-Fi or USB.** Radios with signed Recovery B (B24 or later) can [update over Wi-Fi](https://github.com/RASPIAUDIO/MuseRadio-DEMO/releases/tag/muse-b-66). On an older layout, [install B66 over USB](#install-b66). Leave **Erase all** off to preserve compatible settings.

**Signed Wi-Fi updates** — The player checks for a newer signed release on GitHub about 30 seconds after startup, then daily, with a retry after an hour on network failure. Use **Settings → System** to check manually. A lookup never authorizes an installation.

**With B38 or later installed**, tap the lower dial when the blue offer appears. Read the orange prompt, then tap the lower dial again to install or the upper dial to postpone. The radio waits 45 seconds. Doing nothing postpones the update. The original remote uses two separate **OK** taps or **Back** to postpone. [B38 test notes](edition/recovery/B38.md)

If the orange prompt disappears or the screen stays blank, wait and check again later. Since B63, the player postpones an update if it cannot draw or refresh the confirmation prompt.

#### Which button do I press?

Follow the glowing ring. If you already see the blue offer on the playback screen, start at step 3. B60 is the example version in these simulations.

| 1 · Hold ✓ until Settings opens | 2 · Use the lower dial to check for updates |
|---|---|
| ![Hold the centre CHECK button for 1.2 seconds and release when the menu appears](edition/docs/guide/b61/hold.gif) | ![Turn to System, press to open it and press again on Check for updates](edition/docs/guide/b61/find.gif) |
| **3 · Press once on blue and wait for orange** | **4 · Press again on orange within 45 seconds** |
| ![A single press on the lower dial opens the orange review prompt](edition/docs/guide/b61/review.gif) | ![Use a separate press of the lower dial to confirm and leave power connected through restart](edition/docs/guide/b61/install.gif) |

<details>
<summary>Prefer to wait? Press the upper dial before confirming.</summary>

![The volume dial dismisses the update offer and returns to playback](edition/docs/guide/b61/later.gif)

You can check again from **Settings → System → Check for updates**.
</details>

**With B24–B37 still installed**, use the previous controls to upgrade.

1. When a newer version is offered, hold the lower dial for **1.5 seconds** and release to review it.
2. Within **12 seconds**, tap the lower dial to approve or press **VOL** to postpone. With the original remote, hold **OK** to review, then tap **OK** to approve or **Back** to postpone.
3. Keep power connected. Recovery downloads and verifies the approved image, writes it and restarts the player.

Use the [Recovery instructions](edition/recovery/OTA.md#failure-paths) if an installation is interrupted. Keep a private full-flash backup for rollback. The older Beta 22 application-only kit is for legacy r35 storage. **Never write a legacy image at `0x400000` on layout B.** A clean return to r35 erases settings.

## Troubleshooting

| Symptom | First check |
| --- | --- |
| The USB port is missing or busy | Use desktop Chrome, a data cable and a direct USB port. Close other serial tools and disconnect other configurator tabs. On Linux, check serial permissions. For settings, boot normally. For flashing, enter BOOT. |
| Wi-Fi setup keeps returning | Use a 2.4 GHz network. Press **2** on the network list to rescan. For a hidden SSID use **3**. Try the phone or USB editor for special characters. |
| System will not save a display change | Exit Settings on the Muse first. The on-device menu locks those settings while open. |
| USB audio is missing from the list | Start the Muse normally. Use a USB data cable and check that the computer lists **Muse Radio** as a sound device. A charger or sleeping host may supply only power. |
| The screen says **Waiting for USB audio** | Select the Muse as the computer output and play sound, or press a preset to return to a station. |
| **Waiting for LMS** | Standalone listening remains available. Check the server address and network, or disable Squeezelite if you do not use LMS. |
| LMS sounds distorted | [Check the LMS channels, gain and clipping counters](#check-lms-audio) during the affected passage. |
| FIP is silent while the web page still responds | For **STOPPED**, press the lower dial. For **MUTED**, press **VOL**. B37 and later retry a stalled station automatically. If it stays silent, try another station to check the connection. [How stream recovery works](edition/recovery/B37.md#internet-radio) |
| The cover is missing | Check whether the sender supplies artwork. For a radio station the logo or track cover can change independently of the title. USB provides no cover. |
| A voice command does nothing | Leave the Share menu, confirm the microphone is connected and look for **Local wake mic ON**. For Assist, check the encrypted connection and pipeline. Try push-to-talk. |
| The alarm says **Waiting for network time** | Connect to Wi-Fi after power-up, check the time zone, then verify the clock and alarm schedule. |
| An update is missing | Compare the USB package label with the signed OTA channel. The radio offers only a newer signed version. |

### RFI on Lyrion Music Server

The radio migrates the retired factory RFI URL while keeping custom presets. For an older favorite stored in LMS, update its stream there to `http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3`. Check the LMS log for DNS errors if the station works locally but fails through the server.

### Open Advanced Squeezelite over Wi-Fi

On a computer or phone on the same network, open the Muse’s IP address in a browser and select **Advanced Squeezelite →**. If you are connected by USB, the web installer shows **Advanced Squeezelite · Wi-Fi** above System when the Muse has a private LAN address. Find the IP address under **Settings → About** or in your router’s connected-device list.

- **Player** and **Audio** share the player settings and sound controls with System. Check the source, codec, input and I²S rates, sync status, short writes and buffer events.
- **Network** and **Hardware** show the Muse’s address, Wi-Fi signal, CPU load and free memory.
- **NVS** shows saved player settings in read-only form. **Console** records playback changes during this visit. Use **← Muse Radio** to return to System.

<p align="center"><img src="edition/docs/guide/advanced.png" width="660" alt="Advanced Squeezelite over Wi-Fi with navigation, ten-band equalizer, loudness and FLAC diagnostics"></p>

For a quick check, open **Settings → Audio → Diagnostics**. Without a configured wake word you can also hold **VOL** for 1.2 seconds and release. In `/api/system`, compare **output_rate** and **radio_buffer_bytes** with **buffer_events**, **radio_missing_buffers** and **short_writes**. A responsive web page or zero short writes alone cannot confirm audible playback. [Run a read-only endurance check](edition/recovery/OTA.md#checking-for-updates-during-playback)

## Audio support and beta limits

| Playback path | Formats and limits |
| --- | --- |
| Internet radio | Direct MP3 or AAC streams. Public directory results can be unsupported or temporarily offline. |
| USB speaker | Stereo PCM, 16-bit / 44.1 kHz. Device volume and mute synchronization tested on Windows. |
| LMS | MP3, AAC, ALAC, PCM, WAV, AIFF, FLAC, Ogg FLAC, Ogg Vorbis and Ogg Opus. The stereo player targets up to 24-bit / 96 kHz with 32-bit processing and I²S slots feeding the ES8388. |
| Network services | Codec, rate, timing and metadata depend on the protocol and sender. Native Spotify Connect has been disabled since B64. |

LMS can transcode a file based on the container, server rules or other players in a group. Check the **codec** and **input rate** in diagnostics instead of inferring them from a filename. In earlier tests, native MP3 passed and LMS converted AAC in M4A to FLAC. WAV and AIFF end-of-track tests checked the final frames at 16 and 24 bits. [Playback tests and their limits](edition/MUSE-RESULTS.md)

### Check LMS audio

1. While playing a track through LMS, open **System → Audio diagnostics**. On a phone connected to the same Wi-Fi, visit `http://<radio-ip>/system` using the address in **Settings → About**. On a computer you can also use [Open settings over USB](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3).
2. **LMS channels / ReplayGain** shows the channel mix and the gain requested by the server. If a positive boost would make a peak too loud, the Muse reduces the gain on both channels together for the rest of the track.
3. Compare **Clips / prevented since boot** before and after the part that sounds distorted. The first count tracks samples clipped in the LMS output stage. The second counts samples protected by gain reduction. A rise in the second count alone means the protection worked.

The counters cover the LMS player stage only. Distortion may also come from the recording, EQ or speaker. [B66 test setup and results](edition/recovery/B66.md) · [Download measurements](edition/recovery/B66-acoustics.csv)

## How Muse Radio builds on Squeezelite

The [Squeezelite-ESP32 community](https://github.com/sle118/squeezelite-esp32) built a player for existing Squeezebox libraries, plugins and multiroom systems. We brought the [shared player core](edition/targets/squeezelite-s31/components/squeezelite/) to the Muse Radio S3 and kept the Muse’s own front panel, direct radio player, display, USB audio and ES8388 hardware.

Thanks to [maito78](https://github.com/maito78/MuseRadio-DEMO/tree/beta22-ui) for the [original LMS browser](https://github.com/maito78/MuseRadio-DEMO/commit/9a1af6b9ed847c6e911a90ed63d77d04bdb43219), UI, player and emulator contributions. [Technical history and community credits](edition/MUSE-SQUEEZELITE.md)

## Build and project history

**Try a change without flashing.** From `edition/` run `python firmware.py menu` to explore settings and LMS menus with sample data. Hold **CHECK** for 1.2 seconds to enter Settings. See the [fast simulator and full ESP32-S3 emulator](edition/tools/emulator/README.md) for dependencies and limitations.

**Develop with an AI coding agent.** Give your agent the [starter prompt and engineering guide](AGENTS.md#give-this-to-your-agent) and this source tree. Start with one change, such as “Make the title easier to read across the room.” The guide includes the [GPIO map](AGENTS.md#hardware-map), [ES8388 commands](AGENTS.md#es8388-field-guide) and [tests without a radio](AGENTS.md#run-the-firmware-without-a-radio).

**Build the layout B player.** Use a short path on Windows and a Python interpreter with PlatformIO, Git, CMake and Ninja installed. See the [LVGL build notes and licenses](edition/recovery/B62.md#build). From the repository root, choose a fresh build directory.

```powershell
cd edition
python recovery/prepare.py F:/muse66 66
```

This creates the player. A USB distribution also needs a Recovery pinned to that exact image. Read the [layout B guide](edition/recovery/README.md) and [release procedure](edition/recovery/PUBLISH-OTA.md) before packaging. The [B66 firmware tag](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/muse-b-66) preserves the released source.

[Radio firmware](edition/targets/muse-radio/) · [USB transport](edition/common/serial/) · [Radio & more r35](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/radio-and-more)

<details>
<summary>Release notes and test records</summary>

- [B66 · LMS gain protection, mono playback and dial controls](edition/recovery/B66.md)
- [B65 · Wake sound for hands-free Assist](edition/recovery/B65.md)
- [B64 · Live radio continuity and automatic USB availability](edition/recovery/B64.md)
- [B63 · Black background, radio startup and update confirmation](edition/recovery/B63.md)
- [B62 · New display, spectrum measurements and button guide](edition/recovery/B62.md) · [B61 guide development](edition/recovery/B61.md)
- [B60 · Quick Multiroom and stereo placement](edition/recovery/B60.md)
- [B59 · On-screen Sendspin code](edition/recovery/B59.md) · [Tests](edition/recovery/B59-TESTS.md)
- [B58 · Pairing with an idle Music Assistant connection](edition/recovery/B58.md)
- [B57 · Create and join a Multiroom group from the radio](edition/recovery/B57.md)
- [B56 · Share radio or USB audio between two Muse Radios (experimental)](edition/recovery/B56.md)
- [B55 · Show the rear power switch reminder after an amp mode change](edition/recovery/B55.md)
- [B54 · Revise speaker startup and display German characters](edition/recovery/B54.md)
- [B53 · Save amplifier mode from USB, Wi-Fi or the radio](edition/recovery/B53.md)
- [B52 · Initial speaker amplifier modes on the radio and Wi-Fi](edition/recovery/B52.md)
- [B51 · LMS volume after Stop and Play, plus a startup fix](edition/recovery/B51.md)
- [B50 · Smart Idle, USB silence and automatic screen wake](edition/recovery/B50.md)
- [B49 · FIP and France Musique artwork, station links and migration](edition/recovery/B49.md)
- [B48 · Optional speaker calibration with both microphones](edition/recovery/B48.md)
- [B47 · Speaker EQ, fewer background requests and measurements](edition/recovery/B47.md)
- [B46 · On-device sound profiles and Custom recall, included in B47](edition/recovery/B46.md)
- [B45 · Balanced speaker tuning and three listening profiles](edition/recovery/B45.md)
- [B44 · Smoother Sendspin playback with Music Assistant](edition/recovery/B44.md)
- [B43 · AirPlay 2 startup and Hey Jarvis during source changes](edition/recovery/B43.md)
- [B42 · Internal memory, Hey Jarvis during LMS startup and USB playback diagnostics](edition/recovery/B42.md)
- [B41 · Radio stop and resume, Home Assistant controls and LMS diagnostics](edition/recovery/B41.md)
- [B40 · Custom startup image over USB and Wi-Fi](edition/recovery/B40.md)
- [B39 · Simpler buttons, Actions and Wi-Fi recovery](edition/recovery/B39.md)
- [B38 · Update controls, microphone processing and test results](edition/recovery/B38.md)
- [B37 · Wake words during USB playback, microphone indicators and stream recovery](edition/recovery/B37.md)
- [B36 · Wi-Fi entry, favorites, alarm clock, meters, station search and USB 2](edition/recovery/B36.md)
- [B35 · Local menus and display](edition/recovery/B35.md)
- [B34 · Short and quiet voice replies](edition/recovery/B34.md)
- [B33 · Conversations, infrared learning and CPU measurements](edition/recovery/B33.md)
- [B32 · Timer progress](edition/recovery/B32.md) and [B31 · Voice verification, announcements and EQ](edition/recovery/B31.md)
- [B30 · Local wake words](edition/recovery/B30.md) and [B28 · Home Assistant](edition/recovery/B28.md)
- [Sendspin Duplex](edition/recovery/DUPLEX.md) and [B26 · Infrared controls](edition/recovery/B26.md)
- [B25 · OTA tests](edition/recovery/B25-TESTS.md) and [B24 · Recovery tests](edition/recovery/B24-TESTS.md)

</details>
