# Muse Radio · Wake words and voice controls

[Français](VOIX.md) · [Install B30](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) · [Copy the FIP example](fip-assist-en.yaml) · [Main guide](../../README.md)

## B30 · Choose a wake word

Connect a microphone to the Muse. The radio listens locally for **one selected phrase at a time**. Try starting preset 3 first. This works without Home Assistant, a token or a voice server.

| Open settings | Steps |
|---|---|
| Wi-Fi | On the same network, open `http://<radio-ip>/system` using your Muse’s IP address. |
| USB | Start the Muse normally. In desktop Chrome, open the [configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3), click **Open settings over USB**, select the running Muse and open **System**. |

1. Go to **System → Services → Hands-free voice**. Under **Wake word**, select **Okay Nabu**, **Hey Mycroft** or **Hey Jarvis**.
2. Under **When heard**, choose **Play preset 3**. Make sure button 3 has a station. Set **Say “Stop”** to **Off** to listen only for the selected phrase.
3. Click **Save voice settings**. Close the menus on the Muse and return to the playback screen. Hold the **upper volume dial (VOL) for 3 seconds**, then release. Look for **Local wake mic ON**.
4. If you picked **Hey Jarvis**, say “Hey Jarvis.” The Muse starts the station assigned to button 3. The phrase alone triggers the preset.

**To change the action**, select another option under **When heard**, save and hold VOL again.

| Action | What happens |
|---|---|
| **Play preset 1, 2 or 3** | Starts the station on that button. |
| **Pause or silence playback** | Stops live radio until unmuted, requests pause from LMS or a compatible Sendspin group, or mutes the Muse for other sources. |
| **Ask Home Assistant** | After pairing, say your wake word, wait for **MIC ON**, ask your question and pause. Press **CHECK** to cancel. |

**To stop listening**, hold VOL for 3 seconds again. Restarting or saving voice settings also disarms the microphone. To clear the selection, choose **Wake word → Off** and save. You can still hold the lower station dial to talk to Assist.

Wake detection keeps ambient audio on the radio. With Assist, only the request after wake-up goes to Home Assistant. USB microphone capture and Sendspin Duplex sharing have separate controls. End sharing and return to the playback screen before arming. If music masks your voice, turn it down or use the lower dial. Music and TV can trigger the optional **Stop** command. [Tests and limitations](B30.md)

## Ask Home Assistant to play FIP with the station dial

From the playback screen, press and hold the **lower dial**. Wait for the red **MIC ON** banner. Say “French music please” while holding the dial, then release it. With the automation below, the Muse announces FIP and switches to **Sendspin**.

![Front panel showing the lower station dial to hold and the CHECK button to cancel](../docs/guide/voice-dial.svg)

The 0.4-second delay keeps a short click available for selection. Tap **CHECK** while holding to discard your question. Holding for 15 seconds also discards it. The upper dial still controls volume, mute and audio information.

## What you need

- A **Muse Radio ESP32-S3** running B30 with a compatible microphone connected, Wi-Fi and a USB data cable for initial setup. You can disconnect the computer after pairing if the radio stays powered.
- **Home Assistant** with an Assist pipeline that includes speech recognition and speech output. Choose English and the built-in Home Assistant conversation agent for this example.
- **Music Assistant Server**, its [Home Assistant integration](https://www.home-assistant.io/integrations/music_assistant/), the Sendspin player provider and Radio Browser for FIP. Keep the devices on the same local network. LMS is optional.

![The Muse sends your voice to Assist through ESPHome. Home Assistant asks Music Assistant to send FIP back through Sendspin.](../docs/guide/voice-path.svg)

The first connection is enough to ask for the time. Set up both to play music. **Leave Sendspin Duplex sharing off** while using voice commands.

## 1. Connect the microphone to Assist

![Enable / show key provides the ESPHome encryption key. Show pairing token provides a separate Sendspin token.](../docs/guide/voice-keys.svg)

1. Start the radio normally, outside BOOT mode. In desktop Chrome, open the [USB configurator](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3). Click **Open settings over USB**, select the Muse and open **System → Services**.
2. Under **Home Assistant**, click **Enable / show key**. Copy the private key within one minute. You can display it again over USB. Keep it private. Note the radio’s IP address and click **Restart radio**.
3. In Home Assistant, open **Settings → Devices & services → Add integration → ESPHome**. Choose the discovered Muse or enter its IP address and port **6053**. Paste the encryption key. Keep the Squeezelite firmware installed.
4. Open the Muse ESPHome device and check the voice satellite’s preferred assistant. Choose your English pipeline. Once connected, the radio’s **Home Assistant** status should read **Connected**.
5. On the playback screen, hold the lower dial, wait for **MIC ON**, ask “What time is it?” and release. The Muse silences local playback for the exchange, then resumes at the current position if the source has not changed. Check volume and mute if the answer appears on screen but you cannot hear it.

## 2. Test the music connection

1. Under **System → Services**, check **Enable Sendspin**, name the player and click **Save Sendspin settings**. Restart after changing these settings.
2. In Music Assistant, enable the [Sendspin provider](https://www.music-assistant.io/player-support/sendspin/) and select the Muse. If prompted for a **Pairing token**, click **Show pairing token** in the radio’s Sendspin settings and enter it in Music Assistant. Keep existing pairings if already connected.
3. In Music Assistant, find **FIP** on Radio Browser. Add the main station to your library and play it on the Muse. Check that the display says **Sendspin**. Stop the test stream.
4. In Home Assistant, go to **Settings → Devices & services → Entities** and filter by **Music Assistant**. Copy the Muse player entity ID. Yours may differ from `media_player.muse_radio_sendspin`. Avoid selecting the LMS player or the Assist satellite.

## 3. Give FIP a voice shortcut

1. Copy the [example automation](fip-assist-en.yaml). In Home Assistant, open **Settings → Automations & scenes**, create an empty automation and select **⋮ → Edit in YAML**.
2. Paste the example. Replace `entity_id` with the ID from step 2. Save and enable the automation. **This replaces the selected player’s queue.** Home Assistant runs the action itself. The radio needs no extra permission to perform actions for this example.
3. Type “French music please” into Assist first. Then try the dial. The rule selects the exact FIP station by its URI, avoiding a search for a short station name.
4. For another station, duplicate the rule and change the phrase, station URI in `media_id` and spoken response. To turn on a light or run a scene, change the action in Home Assistant.

**Tested on the bench** · “I want to listen to my favourite French radio station” started FIP with an English pipeline. The firmware does not create automations in your Home Assistant instance.

## Troubleshooting

| Symptom | Check |
| --- | --- |
| No red banner | Return to the playback screen. Close the LMS browser, setup, audio information or update prompt. Stop sharing with CHECK and check for **Connected**. |
| Typing works, speaking fails | Check the microphones and satellite language. In Home Assistant’s voice assistant settings, open the assistant’s debug view and read the transcript. |
| Asking the time works but FIP does not start | Check the automation trace, the Music Assistant player and Radio Browser. Try the action from Home Assistant. |
| Music plays in another room | Check the target entity and its groups. This automation always uses the specified player. |

### Privacy

The Muse keeps the phrase in RAM until release. Cancel before release to discard it. After release, processing and retention depend on your local or cloud Assist configuration. The PC’s USB microphone operates independently. [Live sharing](DUPLEX.md) uses **CHECK for 2 seconds**, followed by **1** for PC audio or **2** for the microphone. It needs a compatible server. Speaker mute does not stop a shared input. Tap **CHECK** to stop sharing.

[Technical guide and tests](HOME_ASSISTANT.md) · [ESPHome integration](https://www.home-assistant.io/integrations/esphome/) · [Custom Assist sentences](https://www.home-assistant.io/voice_control/custom_sentences/)
