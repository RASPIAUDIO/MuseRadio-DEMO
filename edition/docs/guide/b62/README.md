# Muse Radio S3 · User guide

**Unified firmware B66** &nbsp; · &nbsp; [First listen](#first-listen) &nbsp; · &nbsp; [Controls](#controls) &nbsp; · &nbsp; [Settings](#settings) &nbsp; · &nbsp; [More ways to listen](#more-ways-to-listen) &nbsp; · &nbsp; [Updates](#updates) &nbsp; · &nbsp; [Help](#help)

<p align="center">
  <img src="fip.png" width="31%" alt="FIP playing live with a frequency spectrum and preset 3 highlighted">
  <img src="vu.png" width="31%" alt="The same station with the analog VU needle in place of the bars">
  <img src="clock.png" width="31%" alt="Dim clock showing the date, time and station">
  <br>
  <em>FIP with two different meters, then the clock when playback stops. These three screens come from the B62 simulator.</em>
</p>

## First listen

You need a **2.4 GHz Wi-Fi network** with internet access for live radio. You can listen without a computer, an account or a music server.

1. Switch on the Muse. At the QR screen, **press the lower dial** to scan. Turn it to find your network and press to select it.
2. Turn the lower dial to highlight each character of your password and press to add it. **3** jumps between lowercase, uppercase, numbers and symbols. **2** deletes the last character.
3. Press **✓ CHECK** to connect. After the restart, the **Button guide** opens on a new setup. Press the lower dial for each tip or **1** to exit.
4. Try a factory preset. Tap **1** for RFI, **2** for France Culture or **3** for FIP. Turn the **upper dial** to adjust the volume.

<p align="center">
  <img src="wifi.png" width="31%" alt="Password entry with a highlighted letter and a masked example password">
  <img src="settings.png" width="31%" alt="Settings with Connections selected">
  <img src="connections.png" width="31%" alt="Connections with Wi-Fi portal selected">
  <br>
  <em>Use the dial to type. To change networks later, hold ✓ for 1.2 seconds and choose Connections → Wi-Fi portal.</em>
</p>

<details>
<summary><strong>Prefer to type on a phone or computer?</strong></summary>

- **Phone** · Scan the QR code on your Muse and join its temporary network. If the setup page stays closed, open [192.168.4.1](http://192.168.4.1/) while connected to that network. Select your home Wi-Fi, enter the password and choose **Save network**. Reconnect your phone to home Wi-Fi.
- **Computer** · Start the Muse normally with a USB data cable. In desktop Chrome, open the [USB configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3). Choose **Open settings over USB → Wi-Fi**, enter your network details, select **Save network** and restart the radio.

</details>

## Controls

Find **✓ CHECK** between the two microphone sockets, just above the three numbered buttons. If the screen is asleep, press once to wake it. [See the front panel](../front.svg).

| Lower dial · Stations | Upper dial · Volume |
|:---:|:---:|
| ![Lower dial highlighted for browsing and playing a station](stations.png) | ![Upper dial highlighted for volume and mute](volume.png) |
| **Turn** to browse, then **press** to play. On the playback screen, **press** to stop or resume. | **Turn** to adjust. **Press** to mute or unmute. |
| **1 · 2 · 3 &nbsp; Presets** | **✓ CHECK &nbsp; Source and settings** |
| ![Button 1 highlighted as the first of three favourites](favourites.png) | ![CHECK highlighted above the middle preset](check.png) |
| **Tap** to play. **Hold for 2 seconds** to replace a favourite. | **Tap** to change source. **Hold for 1.2 seconds** for Settings. |

**Save your first favourite.** Tune in with the lower dial. While the station is playing, hold **1**, **2** or **3** until **Release to confirm** appears. Release and look for **Saved to preset** followed by the number. The new station replaces the previous assignment.

**Replay the tour.** Open **Settings → Button guide** at the bottom of the list. Turn the lower dial to browse, press **2** to advance or **3** to go back. **1** or **✓** exits. Radios with saved Wi-Fi networks normally skip the tour after an upgrade.

### Stop, mute or pause

From the playback screen, **click the dial without turning it**. In a list or menu, a click selects the highlighted item. If the screen is asleep, the first click wakes it. [Update prompts](#updates) take priority.

| Upper dial · Radio | Lower dial · Radio | Lower dial · LMS |
|:---:|:---:|:---:|
| ![MUTED with moving spectrum](../b66/muted.png) | ![STOPPED with a flat spectrum](../b66/stopped.png) | ![PAUSED in Squeezelite](../b66/paused.png) |
| The station keeps streaming. Press again to hear it. | The stream closes. Press again to join the live broadcast. | LMS pauses playback. Press again to resume. |

*Screens from the B66 simulator.* If you stop a muted station, it stays muted when you restart it. Press **VOL** to restore sound. On the remote, hold **OK** for about a second and release to stop or restart live radio.

## Settings

Hold **✓** until Settings opens. Turn the **lower dial** to move, press to select, turn to adjust and press again to keep a value. In the menu, **1** exits, **2** selects and **3** goes back. Tap **✓** to leave.

<p align="center">
  <img src="eq.png" width="320" alt="Ten-band equalizer with 125 Hz selected at plus two decibels">
  <br>
  <em>In Audio, scroll to a frequency to see all ten bands. Here, 125 Hz is raised by 2 dB.</em>
</p>

| I want to… | Choose in Settings |
| --- | --- |
| Hear voices more clearly | **Audio → Sound profile → Speech**. Try **Balanced** to return to the default sound. |
| Change the moving bars to a needle | **Screen → Meters → Analog VU**. Choose **Spectrum** for bars. |
| See a bedside clock | In **Screen**, set **Time zone**, then **Idle mode → When playback stops** and **Clock when off → On**. The clock appears after 30 seconds of inactivity once playback stops. |
| Fall asleep to music | **Sleep timer** mutes playback after 15, 30, 45, 60 or 90 minutes. Choose **Off** to cancel. |
| Wake up to a station | In **Alarm clock**, set **Hour**, **Minute**, **Repeat**, **Sound** and **Volume**. Turn **Alarm** on. When it rings, **1** snoozes and **3** or **✓** stops it. |
| Start on a particular source | Under **Sources → Start-up source**, choose **Radio**, **Squeezelite**, **Last used** or **USB audio** with a connected computer. |

### Add a station from your browser

1. Find **Settings → About → IP address**. Exit Settings. On the same Wi-Fi, enter `http://<radio-ip>/system` in a browser, replacing `<radio-ip>` with that address. This opens **System**.
2. Open **Radio Settings → Find stations with Radio Browser**. Enter a genre such as `jazz`, choose **Search stations**, select a result and click **Use this stream**. You can also paste a direct MP3 or AAC stream URL under **Manual radio**.
3. Check **Name** and **Preset** before choosing **Save manual radio**. Pick an empty slot from **4–99** to keep existing favourites. Turn the lower dial to find the station.

## More ways to listen

**USB speaker and microphone.** Connect a USB data cable, choose **Muse Radio** as your computer’s sound output, tap **✓** to select USB and play audio. Choose the Muse as your input if you need the microphone. Tap a preset to return to radio. A silent computer keeps USB available. On a charger or battery alone, **✓** skips USB. A saved USB start-up preference will apply again on your next start with a computer.

**AirPlay.** On the same network, choose the Muse in your sender’s AirPlay output list. Stop streaming on the sender to return to the previous source. In **System → Services**, check **Enable AirPlay 2** for AirPlay 2 or clear it for AirPlay 1. Save and restart after changes.

<details>
<summary><strong>Music Assistant · Pair with Sendspin</strong></summary>

In the browser, open **System → Services**. Enable **Sendspin**, name the player, save and restart. In Music Assistant, open **Settings → Players**, select the Muse, then **Configure player → Pair device**. Enter the six digits on your own Muse, including any leading zero. If a menu is open, look in its header. Only enter a code for a request you started. Select the Muse as your player and start a track.

</details>

<details>
<summary><strong>Lyrion Music Server · Browse your library</strong></summary>

Open **System → Squeezelite / LMS** in the browser. Enable Squeezelite and leave the server field blank for discovery. Save and restart. Once connected, tap **✓** from Radio to reach **Squeezelite**. If a computer is connected over USB, the first tap selects USB audio and the second opens Squeezelite. Turn the lower dial to browse and press to select. In the library, **1** returns home, **2** shows Now Playing and **3** goes back. On Now Playing, click the lower dial to pause or resume. Tap **✓** to leave Squeezelite.

</details>

<details>
<summary><strong>Multiroom · Play on two Muse Radios (experimental)</strong></summary>

On trusted Wi-Fi, lower both volumes and play a station or USB audio on the first Muse. Choose **Settings → Multiroom → Share with...** and select the other Muse. **This / other → Left / Right** sends the right channel to the second speaker.

Each volume is independent. To end the session, choose **Stop sharing** on the sender or **Leave group** on the listener. Discovery is on by default and allows another Muse to start playback without a prompt. Choose **Multiroom → Auto discovery → Off** on the listener to opt out.

</details>

<details>
<summary><strong>Home Assistant · Talk with the lower dial</strong></summary>

Connect a microphone and [pair Home Assistant over USB](../../../recovery/HOME_ASSISTANT.md#connect). From playback, hold the lower dial until **MIC ON**, ask a question and release to send. Tap **✓** to cancel. For hands-free use, choose **Settings → Voice → Wake word** and press to confirm. With a word selected, hold the upper dial for **3 seconds** and release to toggle the wake microphone.

**Listen for the tone.** Say your wake word. When **MIC ON** appears, a short tone tells you the Muse is ready, even when LMS playback is paused. If Assist asks a follow-up question, listen for a second tone. Holding the dial for push-to-talk stays silent.

To turn the tone off, open **Settings → Voice → Wake sound**, press the lower dial, turn it to **Off** and press again. Your microphone stays configured. You can also [change the sound over Wi-Fi or USB](../../../recovery/VOICE.md#b65--hear-when-to-speak).

![Voice settings with Wake sound enabled](../b65/wake-sound.png)

</details>

## Updates

Check your version in **Settings → About → Firmware**. For a newer signed release, choose **Settings → System → Check for updates**. Checking alone leaves your installed version unchanged.

| 1 · Blue offer | 2 · Orange confirmation |
|:---:|:---:|
| ![Button guide tip 5 highlights the lower dial to review a blue offer](review.png) | ![Button guide tip 6 shows the lower dial to install or the upper dial to postpone](install.png) |
| Press and release the **lower dial** once. Wait for orange. | Press the **lower dial again** within **45 seconds** to install. Keep power connected through restart. |

These are practice screens from **Button guide**. A real offer appears at the bottom of the playback screen. Only press a second time if you see the orange prompt. To postpone, press the **upper dial** or let the countdown expire. [Watch the five button demonstrations](https://apps.raspiaudio.com/MuseRadio/SqueezeliteEdition/buttons/index.html#update).

## Help

| What you see or hear | What to try |
| --- | --- |
| Your network is missing | Check for 2.4 GHz Wi-Fi. On the network list, **2** scans again and **3** lets you type a hidden network name. |
| A station is silent | For **MUTED**, press the upper dial. For **STOPPED**, press the lower dial. Check the volume. Try another preset. If it plays, check the first station’s stream URL. |
| A track sounds distorted in LMS | On your phone, open `http://<radio-ip>/system` on the same Wi-Fi. Under **Audio diagnostics**, [check the channel mix, gain and clipping counters](../../../../README.md#check-lms-audio) during the track. |
| **Waiting for USB audio** | Start audio on the computer and check its output device. Tap a preset to return to radio. |
| The clock or alarm is wrong | Reconnect to Wi-Fi for network time, then check **Settings → Screen → Time zone** and **Alarm clock → Repeat**. |
| A browser change will not save | Exit Settings on the Muse and retry in the browser. |
| An update was interrupted | Follow the [Recovery instructions](../../../recovery/OTA.md#failure-paths). **Erase all** deletes saved networks, presets and pairings. |

[Back to first listen](#first-listen) &nbsp; · &nbsp; [Muse Radio project](../../../../README.md) &nbsp; · &nbsp; [B66 release notes](../../../recovery/B66.md) &nbsp; · &nbsp; [B62 display notes](../../../recovery/B62.md)
