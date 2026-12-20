# Muse Radio S3 · Squeezelite Edition

**B36 is available over USB** · [Release notes and tests](edition/recovery/B36.md) · [Try the menus on your computer](edition/tools/emulator/README.md)

<p align="center">
  <a href="https://apps.raspiaudio.com/SerialConfig/?device=muse-s3"><img src="edition/docs/guide/install-in-browser.svg" width="460" alt="Install Radio Squeezelite Edition in your browser"></a>
  <br>
  Use Chrome on a computer and a USB data cable. <a href="#install-b36">Step-by-step guide</a>
</p>

**We brought our ESP32-S31 Squeezelite player to the Muse Radio S3.** Keep your Lyrion Music Server (LMS) library and multiroom setup, or use the radio on its own. No server is required for Internet radio, USB audio or AirPlay.

Press **3** for FIP, plug in a laptop for USB audio, or pick **Muse Radio** in LMS. Stop the network stream and the Muse returns to the previous station or USB.

<p align="center">
  <img src="edition/docs/guide/palm-fm.png" width="47%" alt="Internet Radio playing Daybreak on Palm FM, with a palm tree logo, live spectrum and LIVE indicator">
  <img src="edition/docs/guide/night-ferry.png" width="47%" alt="Squeezelite playing Night Ferry by Mira Cove with album art, a spectrum and elapsed time">
</p>

*Live radio on the left, an LMS album on the right. Both screens were captured from Beta 18 running in an emulator. Palm FM, Mira Cove and the artwork were created for this guide.*

**B36** · [Release notes](edition/recovery/B36.md) · [Voice setup](edition/recovery/VOICE.md) · [Remote control](#muse-infrared-remote) · [Compare editions](#lms-is-optional) · [Update over Wi-Fi](edition/recovery/OTA.md) · [Set up Wi-Fi](#connect-to-wi-fi) · [Connect LMS](#connect-lyrion-music-server) · [Browse LMS](#browse-lms-on-the-radio) · [Test results](edition/MUSE-RESULTS.md)

> **For Muse Radio ESP32-S3 with 8 MiB flash and 8 MiB PSRAM.** Back up your radio first. The web installer checks storage before writing and keeps compatible presets and Wi-Fi settings by default. The B36 web installer includes Recovery B for future Wi-Fi updates.

## New in B36

**Set up Wi-Fi with the lower dial.** On the QR screen, press the dial to start. Turn to highlight a network or a character and press to select it. Press **CHECK** to connect. The phone and USB setup options are still available.

| Start on the radio | Pick a network | Enter the password |
| --- | --- | --- |
| ![Press the lower dial beside the QR code](edition/docs/guide/b36/wifi-start.gif) | ![Choose a nearby Wi-Fi network](edition/docs/guide/b36/wifi-choose.gif) | ![Select letters, digits and symbols](edition/docs/guide/b36/wifi-type.gif) |

**Wake up to your favorite station.** Hold **CHECK** for five seconds and choose **Alarm clock**. Set a repeat schedule, volume, fade-in and snooze. The radio can play a local chime if the station fails. Leave the Muse powered and check the clock after a cold start. It needs network time before the alarm can ring.

| Alarm clock | Save a favorite | Mono VU meter |
| --- | --- | --- |
| ![Alarm settings](edition/docs/guide/b36/alarm.png) | ![Preset 2 saved](edition/docs/guide/b36/favorite.png) | ![Single analog needle next to the cover](edition/docs/guide/b36/vu.png) |
| Press **1** to snooze or **3** to stop. | Hold **1**, **2** or **3** for two seconds during internet radio playback to replace that preset. | Choose **Screen → Meters → Analog VU**. One needle follows both channels. Sound stays stereo. |

- **Find stations** by country, genre or language in **System → Radio Settings → Find stations with Radio Browser** over USB or Wi-Fi. Review the stream and preset before saving.
- **Soften source changes** with **Sources → Source fade**. The first stream fades down and the next fades in when audio arrives.
- **Configure the alarm** from **System → Display & sources** over USB or Wi-Fi, or use the radio on its own.

[Illustrated B36 guide](edition/recovery/B36.md) · [Hardware tests and known issues](edition/recovery/B36.md#verification-and-known-issues)

> **B36 USB 2** keeps more internal memory free during update checks. FIP can still fall silent while Wi-Fi remains connected. Switch to another station, then back to FIP to resume. [Test details](edition/recovery/B36.md#verification-and-known-issues)

### On-device controls introduced in B35

**Hold ✓ for five seconds.** Pick a clock, change the sound, set a sleep timer or choose how the radio starts, all with the lower dial. Find the same display and source options in **System → Display & sources** over Wi-Fi or USB. [Button guide](#settings-on-the-radio)

The station list keeps names visible while you browse. The playback screen gives covers more space and shows button hints. With LMS connected, try Podcasts and the longer library lists. Thanks to [maito78](https://github.com/maito78/MuseRadio-DEMO/tree/beta22-ui) for the UI, player and emulator work.

**For developers** · Run `python firmware.py menu` from `edition/` to try the settings and LMS menus at desktop speed with sample data. Hold ✓ for five seconds to open Settings. [Fast UI and full ESP32-S3 emulation](edition/tools/emulator/README.md)

### Voice improvements from B34

**A short answer is enough.** When Assist asks “Red or blue?”, wait for **MIC ON** and say “Blue” or “The second one.” The radio picks up quieter voices and lets you pause briefly in the middle of a sentence.

With FIP playing, the test Muse delivered all five sample phrases to Assist. Whisper transcribed all five correctly. Two conversations also continued without another wake word. [See the test setup and limitations](edition/recovery/B34.md#physical-results-on-the-office-muse-radio).

### Conversations and remote controls in B33

**Read the answer as you hear it.** Ask Home Assistant to play a station. If it asks “Which one?”, wait for **MIC ON** and say “FIP” without repeating the wake word.

<p align="center">
  <img src="edition/docs/guide/b33/question.png" width="270" alt="You ask to play a station">
  <img src="edition/docs/guide/b33/reply-screen.png" width="270" alt="Assist asks which station">
  <img src="edition/docs/guide/b33/listen.png" width="270" alt="MIC ON invites an answer">
</p>

*Simulated Muse display. Continuous conversation is off by default. It requires an armed wake microphone and a follow-up request from Assist. Push-to-talk stays single-turn.*

- [Set up Assist conversations](edition/recovery/B33.md#answer-without-repeating-the-wake-word) with up to three follow-ups.
- [Teach the radio a remote key](edition/recovery/B33.md#learn-an-infrared-key) for any of eleven actions over USB or Wi-Fi. This works without a server.
- [See the CPU measurements](edition/recovery/B33.md#bench-comparison). With local wake detection and echo cancellation active during FIP playback, mean load across both cores fell from 76.2% to 65.8% in short bench runs.

### Timer progress in B32

**See how far your timer has progressed while you listen.** The digits count down and the blue bar fills up. Pause the timer and the bar turns amber. It turns green when Home Assistant signals the end.

<p align="center">
  <img src="edition/docs/guide/b32/before.png" width="270" alt="Pasta with 31 seconds left">
  <img src="edition/docs/guide/b32/message.png" width="270" alt="Door open temporarily replaces the timer">
  <img src="edition/docs/guide/b32/after.png" width="270" alt="Pasta with 23 seconds left and a longer progress bar">
</p>

*B32 simulator. A silent message briefly replaces the countdown. The timer continues and the bar catches up when the message clears.*

[Timer screens and release notes](edition/recovery/B32.md) · [Send a display message from Home Assistant](edition/recovery/MESSAGES.md)

### Also included from B31

[Explore the B31 screens and automation examples](edition/recovery/B31.md).

| New in B31 | What you can do |
|---|---|
| [On-screen timers](edition/recovery/B31.md#start-a-kitchen-timer) | See the next Home Assistant timer while listening, including pause, extra timers and a chime at the end. |
| [Wake sensitivity](edition/recovery/B31.md#hands-free-assist) | Choose one of three levels for the local detector over USB or Wi-Fi. |
| [Next-generation Assist](edition/recovery/B31.md#hands-free-assist) | Optionally let Home Assistant verify a wake word and say the whole request in one breath. |
| [Spoken announcements](edition/recovery/B31.md#announce-a-message-over-music) | Hear a message while the music fades down and back up. |
| [Display messages](edition/recovery/MESSAGES.md) | Show a short text from an automation, even without speech. |
| [Graphic equalizer](edition/recovery/B31.md#sound) | Drag ten points on a curve or adjust a band in 1 dB steps. |


### Start a station with a wake word

Choose **Okay Nabu**, **Hey Mycroft** or **Hey Jarvis**. The Muse listens for one phrase locally. Connect a microphone, open **System → Services → Hands-free voice** over USB or Wi-Fi and choose **Play preset 3** under **When heard**. Set **Say “Stop”** to **Off**. Click **Save voice settings**, return to playback and hold the upper **VOL** dial for **3 seconds**. Release it and say your phrase to play button 3’s station.

You can also control playback or choose **Ask Home Assistant**. Hold VOL again to stop listening. Saving or restarting turns listening off. Loud music can mask a wake word. The lower dial still works for push-to-talk.

[**Illustrated voice setup**](edition/recovery/VOICE.md) · [FIP automation](edition/recovery/fip-assist-en.yaml)

Pair a microphone-equipped Muse with Home Assistant. Hold the **station dial** until **MIC ON**, ask a question and release. Tap **CHECK** while holding to cancel. Ask for the time from the playback screen, or set up Music Assistant and Sendspin to start a favorite station by voice.

[![Press and hold the lower station dial while speaking. Release to send or tap CHECK to cancel.](edition/docs/guide/voice-dial.svg)](edition/recovery/VOICE.md)

Use [Home Assistant shortcuts](edition/recovery/HOME_ASSISTANT.md#buttons) for physical automations. To stream PC audio or a microphone to another speaker, see [Sendspin Duplex](edition/recovery/DUPLEX.md). Leave sharing off for voice commands.

### Make the radio your own

**[Start with the AI coding guide](AGENTS.md#give-this-to-your-agent)** · Give ChatGPT, Qwen, Claude or Grok the [complete guide](AGENTS.md) and this edition's source. Replace the first line of the prompt with your idea, such as “Make the track title easier to read across the room.”

The guide includes the [GPIO map](AGENTS.md#hardware-map), [ES8388 commands](AGENTS.md#es8388-field-guide), [build instructions](AGENTS.md#build-the-right-firmware) and [tests you can run without a radio](AGENTS.md#run-the-firmware-without-a-radio).

### Infrared controls from B26

Use the [infrared remote](#muse-infrared-remote) for station selection, volume, source changes and the LMS browser. [Signed updates](edition/recovery/OTA.md) need your approval and can be postponed.

### Earlier changes in Beta 22

- **Keep the station name on screen.** The title and artist scroll on a separate line. LMS radio streams use the station name when the server supplies it.
- **Recover missing artwork.** If the small FIP image is unavailable, the radio tries the original. Other supported radio logos get another chance to load. LMS can supply an alternate cover through the server.
- **Listen to RFI again.** The radio replaces the retired factory stream in saved presets and the station catalog on startup. It keeps custom URLs and preset order. For an old favorite saved in LMS itself, [update the stream there](#rfi-on-lyrion-music-server).

#### RFI on Lyrion Music Server

Use `http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3`. If preset **1** plays on the Muse but the same stream fails in LMS, check the LMS server log for a DNS lookup failure. The direct radio and the server resolve the address independently.

### Also included from Beta 21

- **Browse LMS from the front panel.** Pick an album, playlist, favorite or radio service with the [station dial and buttons](#browse-lms-on-the-radio). Thanks to [maito78 for the original browser](https://github.com/maito78/MuseRadio-DEMO/commit/9a1af6b9ed847c6e911a90ed63d77d04bdb42219).
- **WAV and AIFF play through to the end.** This release includes the Beta 20 fix for incomplete stereo frames at a buffer boundary. Native MP3 playback is still available.

**Beta 21 tests** · All 13 playback cases passed with Lyrion 9.0.3 and an emulated Muse. WAV and AIFF matched the reference through the final frame at both 16 and 24 bits. LMS converted AAC in M4A to FLAC in our setup. [See the results, including the Beta 22 hardware checks](edition/MUSE-RESULTS.md).

## Why a Squeezelite Edition?

For years, the [Squeezelite-ESP32 community](https://github.com/sle118/squeezelite-esp32) has made it possible to build small network players that fit into an existing Squeezebox system. We wanted to keep that investment in libraries, plugins and multiroom setups while making the first listen as simple as pressing a station button.

This edition brings the **Squeezelite player core we developed for the upcoming [ESP32-S31 project](https://github.com/RASPIAUDIO/squeezelite-esp32)** to the Muse Radio’s **ESP32-S3**. The S31 code handles the LMS connection, stream buffering, decoding and playback timing. The Muse keeps its own r35 front panel, station player, display, USB audio and ES8388 audio hardware.

## LMS is optional

Internet radio, USB audio and AirPlay work without a home server. Add Lyrion Music Server (LMS) for your library, plugins and synchronized rooms. Sendspin uses a compatible server such as Music Assistant.

| On Muse Radio S3 | Standard Squeezelite | Radio Squeezelite Edition |
| --- | --- | --- |
| Listen without LMS | ✓ AirPlay 1 | ✓ Internet radio, USB audio and AirPlay 1 or 2 |
| LMS library and multiroom | ✓ | ✓ Wi-Fi discovery and library browsing on the radio |
| Internet radio | Via LMS | ✓ Direct MP3 and AAC streams, 99 presets and 3 quick buttons |
| Sendspin | — | ✓ Music Assistant |
| Audio outputs | ✓ Speakers and headphone jack | ✓ Speakers and headphone jack |
| USB audio | — | ✓ Stereo playback and mic over one cable |
| Volume control | Local dial | ✓ Dial and Windows volume stay in sync, including mute |
| Auto-return to radio or USB | — | ✓ Restores the source and volume when streaming stops |
| Color display | ✓ Configurable artwork and spectrum | ✓ Title, artist, 120 × 120 cover, spectrum and timer or LIVE |
| FLAC via LMS | 16-bit player | ✓ Up to 24-bit / 96 kHz with 32-bit processing |
| 10-band EQ and loudness | ✓ Up to 48 kHz | ✓ Up to 96 kHz, adjustable without LMS |
| Setup and diagnostics | ✓ Wi-Fi settings | ✓ QR setup, USB and Wi-Fi settings, live audio diagnostics |

*Standard refers to the Muse Radio S3 build under [Legacy](https://github.com/RASPIAUDIO/raspiaudio.github.io/tree/main/MuseRadio/Squeezelite). Other [Squeezelite builds](https://github.com/sle118/squeezelite-esp32#performances) vary. Artwork depends on the source. USB shows PCM status.*

With Squeezelite enabled, the Muse looks for LMS over Wi-Fi in the background. You can listen to a station or use USB while it looks.

## What you can play

| Source | How to start | What the Muse displays |
| --- | --- | --- |
| **Internet radio** | Choose a preset or save a direct MP3 or AAC stream. Requires Wi-Fi and Internet access. | Station, live title, logo and **LIVE** when available. The built-in FIP preset can also show the current track’s cover. |
| **USB Audio 2.0** | Select **Muse Radio** as the computer’s audio output. The USB microphone and serial settings remain available. | Device name, PCM rate and stereo activity, or a waiting screen when the PC is idle. |
| **AirPlay 1 or 2** | Choose the Muse in the sender’s audio output menu. Select the AirPlay version in **Services**. | Title, artist, artwork and time when the sender supplies them. |
| **Sendspin** | Pair the Muse with Music Assistant, including installations managed through Home Assistant. | Title, artist, cover and elapsed time or **LIVE**. |
| **Squeezelite / LMS** | Select the Muse in Lyrion Music Server and play your library, a playlist or a plugin stream. | Track, artist, cover and playback position or **LIVE** from LMS. |

The display scrolls long titles beside a **120 × 120** cover and an animated spectrum. It accepts JPEG and PNG images within the player’s memory limits. A source icon takes the place of missing artwork. Standard USB audio provides no song title or cover from the PC.

### What happens when someone starts streaming?

Start a station or play USB audio, then start a track from LMS, Sendspin or AirPlay. The network player takes the speakers. **Stop** the network stream to restore the previous local source and its volume. **Pause** in LMS keeps the player selected. Tap **CHECK** to return locally without reaching for the sender.

If two network sources compete, **AirPlay** has first priority, followed by **Sendspin**, then **LMS**. A displaced network track is discarded. The automatic return target is the previous station or USB.

## Front panel

![Muse Radio front view showing the volume and station dials, CHECK button and three preset buttons](edition/docs/guide/front.svg)

| Control | Everyday use |
| --- | --- |
| **Volume** · upper dial | Turn for level, press to mute or unmute. Hold for about 1.2 seconds and release to view audio diagnostics. Press any button to close them. |
| **Stations** · lower dial | Turn to browse saved stations and press to play the highlighted one. While LMS plays, press to pause or resume. Hold for push-to-talk. |
| **1 · 2 · 3** | Jump to a station even during USB playback. The defaults are RFI, France Culture and FIP. Hold a key for two seconds during internet radio playback to replace that preset. In the menus and on the Squeezelite page, they do what the hints at the bottom of the screen show. |
| **CHECK** · short press | Cycle through Radio → USB → Squeezelite → Radio. Squeezelite appears only while LMS is connected. During an incoming network stream, return to the local source. |
| **CHECK** · hold 5 seconds | Open the [settings menu](#settings-on-the-radio). Tap **CHECK** to leave it. |

When the screen has turned off, the first press only wakes it.

## Settings on the radio

![Settings on the simulated Muse](edition/docs/guide/b35/settings.png) ![Connections on the simulated Muse](edition/docs/guide/b35/connections.png)

Hold **CHECK** for five seconds. Turn the lower dial to move and press it to select. **1**, **2** and **3** are Exit, Select and Back. Select a value, turn the dial to change it and press again to keep it. The menu closes after 30 seconds without input.

| Menu | What you can change |
| --- | --- |
| **Connections** | Check Home Assistant and Sendspin status or open the [Wi-Fi setup portal](#connect-to-wi-fi) for dial or phone setup |
| **Screen** | Colour, brightness, screen off on battery (30 seconds by default) and on USB power, a dim clock instead of a black screen, time zone and Spectrum or Analog VU |
| **Sources** | Start-up source (Radio, USB audio, Squeezelite or the last used). Optional return to radio from silent standby when LMS, AirPlay, Spotify or Sendspin stops, or when the USB cable is pulled. Enable Source fade for softer transitions. |
| **Sleep timer** | Mute and turn the screen off after 15 to 90 minutes |
| **Audio** | Diagnostics, equalizer, loudness and ten band gains |
| **Voice** | Wake word, sensitivity and conversation. Changing a voice setting disarms local wake detection. Hold VOL for three seconds on the playback screen to arm it again. |
| **System** | Check for updates, restart, forget Wi-Fi. Press twice to confirm. |
| **About** | Firmware, IP address, Wi-Fi, battery, memory, CPU frequency, uptime and LMS server |
| **Alarm clock** | Schedule a station or chime, choose the volume and set fade-in and snooze |

## Muse infrared remote

Point the supplied remote at the radio. No pairing is needed.

To customize it, open **System → Infrared remote**, select an action and click **Learn**. Press a compatible NEC key within 12 seconds, then click **Save key**. Unmapped keys keep their original functions. For updates, use the lower dial or the original, unmodified OK key. [Remap or restore keys](edition/recovery/B33.md#learn-an-infrared-key).

| Key | Playback | LMS browser |
| --- | --- | --- |
| **VOL + / −** | Adjust the volume. Hold to repeat. | Same |
| **Mute** | Mute or restore the volume once per press | Same |
| **← / ↑** or **→ / ↓** | Browse saved stations. Hold to scroll. | Previous or next row |
| **OK** | Play the highlighted station. Otherwise toggle audio info, or play/pause on the LMS playback screen. | Open or select the highlighted row |
| **Back** | Cancel station selection or close audio info | Go back one level |
| **Home** | Same as a short CHECK press, including returning from AirPlay or Sendspin | Jump to the top menu |
| **Heart** | Cycle through presets 1, 2 and 3, skipping empty slots | Return to Now Playing |

The trash button never deletes stations. Use the front panel to open the setup portal.

On **Recovery B with B26 or later installed**, hold **OK** for about two seconds when an update is offered, then release. Wait for the confirmation screen. Tap **OK** again to install, or press **Back** to postpone. B24 and B25 still need the front-panel dials to approve their next update.

## Browse LMS on the radio

**Enter** · [Connect to LMS](#connect-lyrion-music-server). From Internet radio, tap **✓ CHECK** twice, first for USB and then for **Squeezelite**. From USB, tap it once. Turn the **lower dial** to open the menu. If LMS is already playing, just turn the lower dial.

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

After 30 seconds without input, the menu closes and playback continues. Outside the menu, on the Squeezelite page, **1** opens the menu and **2** and **3** skip to the previous and next track. Elsewhere they recall stations. If LMS disconnects, the menu closes and **CHECK** switches only between radio and USB. Leave Squeezelite with **CHECK** and come back later: the song resumes where it stopped.

<a id="install-b31"></a>

<a id="install-b33"></a>

<a id="install-b35"></a>

## Install B36

**USB update.** Install B36 from the webloader. This release does not trigger an OTA notification. Leave **Erase all** unchecked to keep compatible settings.

### Install directly in Chrome

1. Open the [Muse Radio S3 installer](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) in desktop Chrome. Check that the installer shows **B36**. Connect a USB data cable.
2. Hold the BOOT button inside the headphone jack while powering on, then release it. Leave **Erase all** off. Click **Install Radio Squeezelite Edition** and choose the ESP32-S3 bootloader port.
3. Wait for verification. Restart normally, click **Open settings over USB**, then select the running Muse Radio. Its port name can change after the update.
4. To roll back from layout B, restore your own complete backup. A clean r35 reinstall requires **Erase all** and loses your settings.

Compatible Radio Stable and r35 storage keeps its station list. A blank chip or empty station storage gets factory presets. An unknown layout stops the normal installation. **Erase all permanently deletes presets, Wi-Fi networks, pairings and other settings.**

### Archived Beta 22 kit for r35 only

Do not use this kit on layout B.

1. Confirm the r35 layout and keep a private full-flash backup. Download the [update kit](edition/releases/beta22/Muse-Radio-Squeezelite-beta22.zip), extract it and open a terminal in the folder containing `web`.
2. Run the following command and leave the terminal open.

   ```sh
   python -m http.server 8767 --bind 127.0.0.1 --directory web
   ```

3. Open the [local USB Configurator](http://127.0.0.1:8767/SerialConfig/) in desktop Chrome. Select **Muse Radio S3 - Squeezelite Edition beta**.
4. Connect a USB data cable. Hold the BOOT button inside the headphone jack while powering on, then release it. Click **Update firmware**, choose the ESP32-S3 bootloader port and wait for verification.
5. Restart normally. Click **Open settings over USB** and select the running Muse Radio. The serial port can change after flashing. Close any serial monitor that has the port open.

![Local installer with the Squeezelite Edition selected and the separate Open settings over USB button](edition/docs/guide/installer.png)

**Keep your presets.** The kit writes the application partition only. Leave flash erase off. To go back, select **Muse Radio S3 - Restore official r35** and repeat the update procedure. Both images leave the settings partition in place. [Verify the SHA-256 checksums](edition/releases/beta22/SHA256SUMS).

## Which interface should I open?

| I want to… | Open | Connection |
| --- | --- | --- |
| Set up Wi-Fi before the radio is online | **Open settings over USB → Wi-Fi**, or the on-screen QR portal | USB or the Muse setup hotspot |
| Change presets, services, player settings or sound | **System** in the USB Configurator, or `http://<radio-ip>/system` | USB or Wi-Fi |
| Inspect the Squeezelite player in detail | **Advanced Squeezelite** or `http://<radio-ip>/advanced` | Wi-Fi |
| Browse albums, manage queues and group players | The LMS web interface, usually `http://<server-ip>:9000/` | Local network |

**The Muse runs the player. Your computer, NAS or other server runs LMS.** USB can configure the player even before Wi-Fi is ready. LMS streams audio over the network. The **Advanced Squeezelite** shortcut opens the Muse’s Wi-Fi address even when you click it inside USB settings.

*The browser screenshots below use the actual installer and firmware pages with simulated device responses. Replace the example addresses with your own.*

### Connect to Wi-Fi

**On the radio** — Press the lower knob on the QR screen. Turn to choose a network or a character, press to select it, then press **CHECK** to connect. [See the three animated steps](edition/recovery/B36.md#connect-with-just-the-radio).

Press **3** during password entry to switch character groups, **2** to delete and **1** to go back. Hold the upper dial to reveal the password briefly. Use the phone or USB option for accented characters.

**From your computer** — Choose **Open settings over USB → Wi-Fi**. Pick a scanned network or enter a hidden SSID, type the password and click **Save network**. Use **Scan again** if needed. The eye button shows or hides your entry. **Quick Wi-Fi setup** offers a shorter Improv Serial path.

<details>
<summary>Show the USB Wi-Fi editor</summary>

![USB Wi-Fi tab showing a scanned example network, manual SSID, password visibility and Save network](edition/docs/guide/wifi-setup.png)

</details>

**From your phone** — Hold **CHECK** for five seconds, choose **Connections → Wi-Fi portal** and scan the QR code on **your Muse**. Join its temporary network. If the portal does not open, visit [192.168.4.1](http://192.168.4.1/) while connected to that network. Save your home network, then reconnect your phone to it.

<p align="center"><img src="edition/docs/guide/portal.png" width="320" alt="Example setup screen with a fictional MuseRadio-DEMO hotspot and QR code"></p>

*Example setup screen from the shared r35 interface. Each radio shows its own network name.*

### Save a station to a button

1. Open **System → Radio Settings** over USB or Wi-Fi. Click **3** to edit the third button.
2. Search for **FIP**, optionally filter by **Theme**, then select **FIP Jazz** in the local catalog.
3. Click **Put selected radio in preset**. Press **3** on the Muse to listen. To restore FIP, repeat with **FIP - Music (FR)**.

For a station outside the catalog, use **Manual radio**. Choose a slot from **1 to 99**, enter a name and a direct stream URL, then click **Save manual radio**. Open **All presets** to review the list. The lower dial reaches slots beyond the three front buttons.

<details>
<summary>Show the station search and preset buttons</summary>

![Radio Settings with button 3 selected and the FIP family of stations listed](edition/docs/guide/presets.png)

</details>

### Connect Lyrion Music Server

1. Connect the Muse to the same local network as your LMS server. Open **System → Squeezelite / LMS**.
2. Check **Enable Squeezelite** and choose a recognizable player name. Leave **Lyrion Music Server** empty for discovery, or type the server hostname or IPv4 address.
3. Click **Save player settings**, then **Restart radio**. Reopen System and look for **Connected** and **Active server**.
4. Open the address shown under **Active server** in a browser. In LMS, choose your player and play an album. Stop the track to return to USB or radio.

![USB System tab with Squeezelite enabled, Muse Radio connected to a sample LMS server and the Advanced Squeezelite link](edition/docs/guide/usb-settings.png)

**Waiting for LMS** is expected if you have no server running. The other sources remain usable. You can disable Squeezelite and restart if you prefer.

### Open Advanced Squeezelite over Wi-Fi

On a computer or phone on the same network, open the Muse’s IP address in a browser and select **Advanced Squeezelite →**. If you are connected by USB, the web installer shows **Advanced Squeezelite · Wi-Fi** above System when the Muse has a private LAN address. You can also type the address directly. You can also find the radio in your router’s connected-device list.

- **Player** and **Audio** share the player settings and sound controls with System. Check the source, codec, input and I²S rates, sync status, short writes and buffer events.
- **Network** and **Hardware** show the Muse’s address, Wi-Fi signal, CPU load and free memory.
- **NVS** shows saved player settings in read-only form. **Console** records playback changes during this visit. Use **← Muse Radio** to return to System.

<p align="center"><img src="edition/docs/guide/advanced.png" width="660" alt="Advanced Squeezelite over Wi-Fi with navigation, ten-band equalizer, loudness and FLAC diagnostics"></p>

### Set up AirPlay and Sendspin

In **System → Services**, check **Enable AirPlay 2** for AirPlay 2 or clear it for legacy AirPlay. Click **Save AirPlay settings**. For Music Assistant, enable Sendspin, name the player and click **Save Sendspin settings**. Restart the radio after changing services.

When Music Assistant requests pairing, use **Show pairing token** and enter it in Music Assistant. Keep the token private. **Sendspin status** shows the connection, current server, stream and track. **Forget pairings** clears saved authorizations on restart.

<details>
<summary>Show the AirPlay and Sendspin controls</summary>

![Services panel with AirPlay 2, Sendspin, pairing controls and Restart radio](edition/docs/guide/services.png)

</details>

## Volume and sound

<img align="right" width="30%" src="edition/docs/guide/usb-audio.png" alt="Emulated USB playback screen showing 44.1 kHz stereo PCM">

**One USB volume control.** Turn the dial and the Windows device slider follows. Change the PC level or mute and the Muse follows. No companion app is needed. The microphone and individual application mixers keep their own levels.

**Fine control at low levels.** The Muse uses a shared 0–100 scale. Zero mutes, steps 1–94 use 0.5 dB increments and the final six use 1.5 dB. A network stream starts at the lower of the local and incoming levels. Stop it to recover the previous local volume.

**Ten-band EQ and loudness.** In **System → Sound**, adjust 31 Hz through 16 kHz, enable loudness compensation if desired and click **Save sound settings**. The processor supports 44.1, 48, 88.2 and 96 kHz. To go back to flat, click **Reset bands** and save again. The animated spectrum on the screen is independent of the EQ.

## Audio support and beta limits

- **LMS playback** adds MP3, AAC, ALAC, Ogg Vorbis, Ogg Opus and WAV alongside PCM, AIFF, FLAC and Ogg FLAC. The server may still convert a stream depending on its settings or the other players in a group. The S3 player uses 32-bit processing and I²S slots with a 24-bit ES8388 input. This edition targets up to **24-bit / 96 kHz** for LMS. Rates depend on the source.
- **Beta 18 radio playback** moves decoding to the second core and limits each network read to 2 KiB. On a physical Muse playing FIP, the firmware counted **0 missed DMA blocks in 304 seconds**, down from 34 in 206 seconds on Beta 17. This measures delivery to the audio hardware during a short run. [See the comparison and test limits](edition/MUSE-RESULTS.md).
- **Spotify Connect** remains experimental. The cspot audio-key problem is unresolved. Bluetooth Classic audio is unavailable on the ESP32-S3.
- **Advanced Squeezelite** is tailored to the Muse. It exposes the controls listed above and keeps raw flash editing and cross-board updates unavailable.

## Build and project history

The release sources are in [edition/](edition/). In that folder, copy `toolchains.example.json` to `toolchains.local.json` and set `platformio.python` to an interpreter with PlatformIO installed. Use a short checkout path on Windows.

```powershell
cd edition
python recovery/prepare.py F:/mb36 36
```

[Archived Beta 22 application image](edition/releases/beta22/application-fcd6f280eafb9f99.bin) · 4,150,432 bytes · offset `0x400000` on a verified r35 layout.

[Radio source](edition/targets/muse-radio/) · [Shared S31 player](edition/targets/squeezelite-s31/components/squeezelite/) · [USB transport](edition/common/serial/) · [Technical guide and community contributions](edition/MUSE-SQUEEZELITE.md) · [Radio & more r35](https://github.com/RASPIAUDIO/MuseRadio-DEMO/tree/radio-and-more)
