# Muse Radio · Wake words and voice controls

[Install the current USB build](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3) · [Copy the FIP example](fip-assist-en.yaml) · [Main guide](../../README.md)

## B65 · Hear when to speak

With **When heard → Ask Home Assistant**, say your wake word. The Muse plays a short tone as **MIC ON** appears. Ask your question right away. If Assist asks for more information, the next tone tells you when to answer. The tone means the Muse has opened its microphone for a command. Home Assistant may still be verifying the wake word.

**Wake sound** is on by default, including after an upgrade. It follows the listening volume and mute setting. Turning the sound on does not enable the microphone.

- **Radio** · Hold **CHECK** for 1.2 seconds. Open **Voice → Wake sound**. Press the lower dial, turn it to **Off** or **On**, then press it to save.
- **Wi-Fi or USB** · Close Settings on the Muse. Open **System → Services → Hands-free voice** and change **Wake sound**. The checkbox saves immediately. Leave **Save voice settings** alone unless you also want to change the wake word or its action.

The sound preference survives a restart. Manual push-to-talk, local station shortcuts and the **Stop** command stay silent.

![B65 Voice menu with Wake sound selected and Hey Jarvis armed](../docs/guide/b65/wake-sound.png)

## B34 · Answer quietly

Wait for **MIC ON**, then answer in your normal voice. A short reply such as “Blue” works when the agent has asked you to choose a color. You can hesitate mid-sentence. About 1.4 seconds of quiet ends your reply. If you say nothing, the radio closes the local capture after 3.6 seconds without sending it.

If the start of your answer is missing, wait until the spoken question finishes and the microphone opens. If you need longer pauses, hold the station dial for push-to-talk and release it at the end of the question. Wake sensitivity controls detection of the wake word itself. Quiet-speech handling is automatic.

[How B34 handles speech and what we tested](B34.md)

## B33 · See and hear Assist

[B33 conversations and infrared controls](B33.md)

Hold the lower station knob to speak, then release it for a single reply. With a paired Assist pipeline you can read the transcript and reply while the radio plays the response audio.

For follow-ups, choose **Ask Home Assistant** in **System → Hands-free voice**, enable **Continuous conversation**, save and hold **VOL** for three seconds. Wait for the red **MIC ON** banner before answering. Tap **CHECK** to cancel. Listening stays enabled across restarts until you disable it or submit the wake word form over USB or Wi-Fi.

## B32

[Timer progress](B32.md) · [Display messages and automation examples](MESSAGES.md)

### Wake sensitivity

In **System → Services → Hands-free voice**, choose your phrase. Start with **Standard**. Try **More sensitive** or **Most sensitive** if the Muse misses your voice. Check for unwanted triggers while music is playing.

![Three sensitivity choices in the System settings](../docs/guide/b31/sensitivity.png)

### Optional Assist wake verification

Turn on **Settings → System → Labs → Next-generation voice** in Home Assistant and wait for Voice Support. Choose **When heard → Ask Home Assistant** on the Muse, enable **Verify wake word with Home Assistant (preview)** and save. Look for **Home Assistant verification ready**, then hold VOL for three seconds and release on the playback screen.

![Verification ready and local microphone active in the B31 settings](../docs/guide/b31/verify.png)

With verification ready, say “Okay Nabu, set a timer for eight minutes” in one breath. Once triggered locally, the Muse includes up to 1.5 seconds of preceding audio with the request. Otherwise, wait for **MIC ON**. Local shortcuts stay on the radio.

These are example states with the sensitivity list expanded. [See the timer screens, six new features and automation examples](B31.md).

### Read timers during playback

| Counting down | Next timer with one more pending |
|---|---|
| ![Pasta countdown](../docs/guide/b32/timer-single.png) | ![Tea and one other timer](../docs/guide/b32/timer-multiple.png) |
| **Paused** | **Finished** |
| ![Paused Pasta timer](../docs/guide/b32/timer-paused.png) | ![Pasta timer finished](../docs/guide/b32/timer-done.png) |

The bar shows elapsed time and the digits show time remaining. In these simulator captures **+1** means another timer is pending and **II** means paused. Home Assistant manages the timers and sends the finish event. The chime needs an active connection and audible volume.

## Choose a wake word

![B37 local detection and active microphone icons](../docs/guide/b37/microphone.png)

Turquoise arrows mean the Muse is listening locally. A red microphone means Sendspin microphone sharing, a recent voice transmission to Assist or USB microphone capture. Playing music over USB alone does not turn it red.

**From the radio**, hold **CHECK** for 1.2 seconds (five seconds in B38). Open **Voice → Wake word**, press the lower dial to edit, choose a phrase and press again to confirm. Exit with **CHECK**. Listening starts on the playback screen, including USB audio, and resumes after restart. A word saved by older firmware needs one confirmation on the radio. Changing sensitivity locally preserves your listening choice.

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
| **Ask Home Assistant** | After pairing, say your wake word. Wait for **MIC ON** unless [wake verification](#optional-assist-wake-verification) is ready. Ask your question and pause. Press **CHECK** to cancel. |

**To stop listening**, hold VOL for 3 seconds again. This stays off after restart. To clear the selection, choose **Wake word → Off** and save. You can still hold the lower station dial to talk to Assist.

Wake detection keeps ambient audio on the radio. By default, Assist receives only the request after wake-up. With optional verification ready, a local trigger also sends up to 1.5 seconds of preceding audio. USB microphone capture and Sendspin Duplex sharing have separate controls. End sharing and return to the playback screen before arming. If music masks your voice, turn it down or use the lower dial. Music and TV can trigger the optional **Stop** command. [Tests and limitations](B31.md)

## Ask Home Assistant to play FIP with the station dial

From the playback screen, press and hold the **lower dial**. Wait for the red **MIC ON** banner. Say “French music please” while holding the dial, then release it. With the automation below, the Muse announces FIP and switches to **Sendspin**.

![Front panel showing the lower station dial to hold and the CHECK button to cancel](../docs/guide/voice-dial.svg)

The 0.4-second delay keeps a short click available for selection. Tap **CHECK** while holding to discard your question. Holding for 15 seconds also discards it. The upper dial controls volume and mute. Hold it for three seconds to toggle a configured wake microphone. Audio information is always available in **Settings → Audio → Diagnostics**.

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
2. In Music Assistant, open **Settings → Players** and select the Muse. For a new [Sendspin pairing](../../README.md#set-up-airplay-and-sendspin), choose **Pair device**. When asked for a code, type the six digits shown on the radio. Use **Show pairing token** only when asked for a token. Keep existing pairings.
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

When you use push-to-talk, the Muse keeps the phrase in RAM until release. Cancel before release to discard it. After release, processing and retention depend on your local or cloud Assist configuration. The PC’s USB microphone operates independently. [Live sharing](DUPLEX.md) uses **CHECK for 2 seconds**, followed by **1** for PC audio or **2** for the microphone. It needs a compatible server. Speaker mute does not stop a shared input. Tap **CHECK** to stop sharing.

[Technical guide and tests](HOME_ASSISTANT.md) · [ESPHome integration](https://www.home-assistant.io/integrations/esphome/) · [Custom Assist sentences](https://www.home-assistant.io/voice_control/custom_sentences/)
