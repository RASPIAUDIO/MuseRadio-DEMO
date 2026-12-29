# Muse Radio · Optional Home Assistant

[Illustrated setup](VOICE.md) · [Install the current USB build](https://apps.raspiaudio.com/SerialConfig/?device=muse-s3)

For Muse Radio ESP32-S3 with Recovery B. This is the Squeezelite application with a small encrypted ESPHome Native API endpoint. There is no second application to install, and no Home Assistant account token is stored on the radio.

B30 introduced [local wake words](VOICE.md). To use Assist hands-free, pair first, select **Ask Home Assistant** and save. From B37, confirm the phrase under **Voice → Wake word** on the Muse or hold **VOL** for three seconds during playback. This choice survives a restart. Saving the wake word form over USB or Wi-Fi requires local confirmation again.

From B65, listen for a [short tone](VOICE.md#b65--hear-when-to-speak) when **MIC ON** appears. Change **Voice → Wake sound** on the Muse or use the independent **Wake sound** checkbox in System. Neither changes microphone access.

[B34 short answers and pauses](B34.md) · The Muse handles the end of locally buffered hands-free turns and requests no second voice activity detector from Assist. Push-to-talk and live wake verification keep their existing behavior.

[B33 conversations and infrared controls](B33.md) · Follow-up requests require a conversation ID, streamed speech and a compatible Assist agent.

[B31 guide · graphic EQ, wake sensitivity, optional verification, announcements, timers and display messages](B31.md)

[Send text to the display](MESSAGES.md) · [Timer progress in B32](B32.md)

## Connect

1. Connect the Muse to Wi-Fi. Open **System over USB → Home Assistant → Enable / show key**. Copy the private key within one minute and restart the radio. Keep the key out of screenshots. Only the USB settings bridge can show or remove the key.
2. In Home Assistant, open **Settings → Devices & services → Add integration → ESPHome**. Select the discovered device or enter the Muse IP and port **6053**. Paste the encryption key. A previous ESPHome device with the same Wi-Fi MAC may require reconfiguration.
3. Choose an Assist pipeline with speech recognition and speech output. The conversation agent can be the built-in agent or [OpenAI Conversation](https://www.home-assistant.io/integrations/openai_conversation/) using the separate paid API in Home Assistant. Decide which devices to expose to that agent. No OpenAI key is needed on the Muse.
4. For music, pair the [Sendspin player](DUPLEX.md) separately with Music Assistant. Use its **Music Assistant** media player entity ID, such as `media_player.muse_radio`, in the **Music Assistant player** text entity. Enable **Allow the device to perform Home Assistant actions** for station playback. Assign radio URIs to **Station 1–4**. Avoid mapping the same hold to both a play automation and a built-in station.
5. To disable the endpoint, use **Forget key and HA shortcuts** over USB and restart. This removes only the Home Assistant key, player ID and four HA bindings. The original radio presets, Wi-Fi and Sendspin pairings stay in place.

## Buttons

| Gesture on the playback page | Effect |
| --- | --- |
| Tap 1, 2, 3 or CHECK | Existing presets and source switching |
| Hold CHECK for 1.2 s | Open Settings (B39) |
| Settings → Actions → HA shortcut 1, 2 or 3 | Shortcut event 1–3 and optional assigned station |
| Settings → Actions → HA shortcut CHECK | Shortcut event 4 and optional assigned station |
| Settings → Actions → Sendspin share | Choose an input on a paired radio |
| Tap the station dial | Keep the current selection or navigation action |
| Hold the station dial for 0.4 s | Wait for the red **MIC ON** banner. Keep the dial pressed while you speak and release to send the question to Assist. |
| Tap the volume dial | Mute or unmute |
| Hold the volume dial, then release | With a wake word, toggle the wake mic after 3 s. Otherwise toggle audio information after 1.2 s |
| Tap CHECK during Assist | Cancel and return to normal playback |

A shortcut is a Home Assistant **event** entity. For example, in the automation editor choose the **Shortcut 2** entity, trigger on its state change and select your scene as the action. Leave **Station 2** empty for that use. The B39 Actions menu preserves the four existing event IDs and the `hold` event type. It requires a connection. Ordinary button functions remain available offline.

## Signal paths and privacy

- Music Assistant ⇄ Sendspin. Synchronized playback and optional local input sharing use the B27 pairing, consent and stop controls. Sharing and Assist are mutually exclusive.
- Muse ⇄ Home Assistant. The radio serves a subset of [ESPHome Native API](https://developers.esphome.io/architecture/api/) 1.10. One encrypted client, event and text entities, service calls and Assist audio. No plaintext fallback. The Assist key in NVS is independent of the Sendspin credentials.
- Push-to-talk works from the playback page, including USB audio, the LMS player, internet radio, AirPlay and Sendspin. Close the LMS browser, audio info, setup and USB display first. The update prompt keeps its dial controls. Stop any active Sendspin input sharing before speaking.
- While **MIC ON** is visible the Muse holds the phrase locally in PSRAM (16 kHz mono, up to 480,000 bytes). Releasing the dial starts one Assist request. Tap CHECK while holding to discard the phrase before it leaves the Muse. Disconnecting or reaching the 15-second limit while holding also discards it. After release CHECK cancels the current request but cannot recall audio already sent.
- The Muse does not save a recording. The PC USB microphone works independently. Muting the speaker also silences the spoken answer.
- The program is silenced **locally** while the microphone is active and the reply plays. Other rooms keep playing. The existing transport keeps running, so the listener returns to the current position. This does not rewind a track or pause a group. If an automation intentionally changes the source, the new source is heard. The footer shows the answer. Full-length text and arbitrary fonts are not available on the small screen.
- The [ESPHome Radio AEC design](https://github.com/RASPIAUDIO/esphomeRadio/blob/main/radio.yaml) uses an esp_audio_stack microphone, fixed 48 kHz mixer and synchronized output reference. This player changes its I²S clock with the source. Porting that backend unchanged would create competing I²S owners. A future echo canceller needs a timestamped reference after output processing and a common capture clock, plus an acoustic bench test. B28 uses physical activation with local silence. No wake word or acoustic echo cancellation is enabled.

## Reproduce

From the repository root, use a fresh short build directory outside the checkout.

```sh
python -X utf8 edition/recovery/prepare.py F:/mb28 28
cd edition/recovery/lab
g++ -std=c++17 -Wall -Wextra -Werror -I../../targets/muse-radio/RadioV01 assist_test.cpp -o /tmp/assist28
/tmp/assist28
```

For the integration test use Linux, esp-emu 1.4, TUN, a synthetic Lab FM seed, the Muse co-simulation fixtures (USB and I²S), aiosendspin 12.1.1, aioesphomeapi and esp-idf-nvs-partition-gen. In an empty directory run the following for each scenario, using absolute paths and separate folders.

```sh
unshare -Urn python -u "$LAB_TESTS/duplex_sim.py" "$LAB" "$WEB_S3" "$BUILD" "$SEED" assist
# Other scenarios: pair-usb, assist-usb, combo, mic, usb, mic-usb
```

Set `MUSE_HA_CORE_PYTHON` to a separate Home Assistant Core interpreter to include the config-flow test in `assist`. It initializes a disposable HA instance, synthetic speech entities and a test media service. Only use the isolated emulator network. Never flash the synthetic images. Use the existing Recovery B procedure for hardware, preserving NVS and the rescue partition.

## Push-to-talk tests on the Muse Radio · 2026-12-19

A temporary instrumented build drove the **press and release** of the station dial over USB. It used the GPIO handling path, the Muse microphone, a spoken test question from an external speaker and a local Home Assistant pipeline. Home Assistant transcribed “What time is it?” and generated the answer in each case. The USB counters showed no Assist audio sent during the hold, reply samples at the output after release and an advancing program stream on the same source afterwards. These checks do not establish physical switch feel or subjective sound quality.

| Source | Playback rate | Observation |
| --- | --- | --- |
| Internet radio | 48 kHz | FIP, AAC. The station resumed. |
| USB audio | 44.1 kHz | The PC kept streaming during the question. |
| Lyrion Music Server | 44.1 kHz | FLAC preview on the local LMS server. Verify which server was discovered when multiple SlimProto servers are available. |
| Sendspin | 48 kHz | FIP via Music Assistant. |
| AirPlay 1 | 44.1 kHz | Dedicated legacy receiver with AirPlay 2 disabled. |
| AirPlay 2 | 44.1 kHz | Two consecutive sessions with Assist connected. First stream reported 10 dropped packets, second reported zero. No reported underruns during either question. |

The initial 20-socket configuration ran out of sockets during AirPlay 2 SETUP with the other services connected. The test with 28 sockets resolved the setup error. LMS was retested with this setting. The other four modes were tested on the earlier instrumented build. Use a fresh SDK configuration when rebuilding an existing workspace and check the generated `CONFIG_LWIP_MAX_SOCKETS`.

The released B28 application without simulated USB presses is 4,049,552 bytes. SHA-256 `208417955ee3456127176a3c0e058a1fd7c1a9320f15adc07d8104589117834c`. With this binary, the emulator checked cancellation before release, a stuck dial, recovery after disconnection and USB audio resumption with the microphone and settings available. The private command used for the bench is absent from the application.

## B28 baseline validation before push-to-talk · 2026-12-19

Player `2.0-squeezelite-b28`, ESP32-S3, 4,177,280 bytes. Remaining application space 1,065,600 bytes. SHA-256 `ad9a83413abc3ea8daea1523298e0d4ad319c38370903eabcc8a6feabcb7b87d`. The app and partition hashes were checked before emulation.

| Test | Result |
| --- | --- |
| `pair-usb` | Virtual USB CDC created, retrieved, erased and regenerated an independent key. Pairing from Wi-Fi was refused. |
| `assist` | Wrong key rejected. Encrypted connection, hold, station binding, cancel, disconnect cleanup and station persistence passed. HA Core 2026.12.2 created four events, five text entities and the Assist satellite. A simulated press on button 2 reached HA. HA set the Station 2 text entity and dispatched the correct URI to a test player through `media_player.play_media`. Its local conversation agent answered a time query. A synthetic reply reached the emulated DAC at 660 Hz. |
| `assist-usb` | Measured 1 kHz PC audio, local silence during capture, 830 Hz response, then 1 kHz playback again on the same USB stream. The USB microphone returned 440 Hz and the configurator returned the Muse profile. |
| `combo` | An encrypted HA client stayed connected during simultaneous Sendspin FLAC playback at 48 kHz and USB sharing at 44.1 kHz. Zero dropped input blocks and zero short writes in the sample. |
| `mic-usb` | With HA disabled, microphone sharing, Sendspin playback and the USB microphone worked together. A remote start without local consent and a retry after stop were rejected. |
| IR and host tests | NEC controls on GPIO47, mute, volume, EQ, loudness, LMS display repaint, source handovers, seven voice output rates and 200 consent cycles passed. Chrome checked the settings controls with mocked responses. |

The isolated HA instance also reported unavailable camera and Bluetooth dependencies and a cleanup warning after shutdown. These components were outside the audio test. The tests use generated waveforms and a synthetic transcript. They do not measure intelligibility, acoustic feedback or actual Internet streaming. The HA connection and Assist pipeline were real. The user's Music Assistant instance, microphones and OpenAI account were not used.

## Listening checklist

Try a station, USB playback, LMS, AirPlay and Sendspin. For each, ask a short question and check the red indicator, audible answer, displayed text and correct return volume. Check CHECK cancellation, unplugged network, a second question, mute, the USB microphone and USB settings. Verify each shortcut once in HA and check the ordinary short taps again. Disable HA to return to the standalone configuration.
