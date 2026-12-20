# Hands-free Muse Radio

The Muse recognizes one phrase at a time. No wake-word server is required. The station dial keeps its original push-to-talk gesture even if wake detection is off.

1. In **System → Services → Hands-free voice**, over Wi-Fi or the USB configurator, choose **Okay Nabu**, **Hey Mycroft** or **Hey Jarvis**.
2. Choose **Ask Home Assistant**, **Play preset 1, 2 or 3** or **Pause or silence playback**. The first action needs the [paired Assist connection](../../../../recovery/VOICE.md). The other actions work without Home Assistant.
3. Choose how **Stop** should behave. Choose **Off** for a single trigger. On a fresh installation the default limits Stop to a hands-free Assist exchange. Select **Also during playback** to let a standalone “Stop” interrupt music. A short common word may trigger from the music, a TV or another person. Disable that option if unexpected pauses occur.
4. After a web or USB save, confirm the word on the radio under **Voice → Wake word** or hold **VOL** for three seconds to arm it. B37 and later remember local confirmation after a restart. Repeat the hold to disarm, or choose **Off** to forget the word.
5. For Assist, wait for **MIC ON**, speak, then pause. CHECK cancels the request. If enabled, Stop during the spoken answer cancels that answer. Stop during hands-free capture cancels the request and also applies the playback action.

| Source | Playback action |
|---|---|
| Internet radio | Close the stream and mute. Unmute to reconnect at the live edge. |
| LMS | Request explicit pause through the LMS control API. |
| Sendspin | Ask the server to pause the group if supported. Otherwise mute the Muse. |
| USB audio, AirPlay and other receivers | Mute the Muse locally. The source timeline can keep advancing. |

## B30 audio path

The five-step score averages use cutoffs of 232 for Okay Nabu, 190 for Hey Mycroft, 247 for Hey Jarvis and 128 for Stop on a 0 to 255 scale. Stop only controls local playback or an ongoing Assist turn. It cannot start an Assist turn. Words such as “top” or “stock” can cause false pauses.

Run `python3 edition/recovery/lab/echo_test.py` from the repository root with a C++17 compiler. This host test exercises two simulated acoustic paths with a known delay, a reflection, a stereo 48 kHz reference and a stopped playback clock. Its synthetic attenuation figures do not predict speech recognition rates on a physical radio.

- For Okay Nabu and Hey Jarvis, the radio estimates microphone polarity over 50 ms windows. Strong negative correlation selects (L−R)/2. Positive correlation restores (L+R)/2. B34 keeps that choice when an automatic question or follow-up begins, then keeps measuring. The detector still uses one mono stream and one mono speaker reference. USB stereo, push-to-talk and Sendspin are independent.
- For single-model testing select **Okay Nabu** and set **Stop** to **Off**. Set the local action to pause or play a preset to use it without Home Assistant. Use the local menu or the volume dial to arm detection.
- The playback monitor taps frames actually written to I²S after processing. A bounded 16 kHz mono reference stays in RAM. The detector follows the audio clock, checks the delay against the microphone and runs echo cancellation in its own task. A quiet input bypasses processing. The USB microphone, Assist request payload and Sendspin share keep their original audio paths.
- The inference stack and queue use PSRAM to leave internal memory for Wi-Fi. The microphone pump runs away from the AAC decoder. Saving voice settings remotely disarms detection until local confirmation.
- Under `ha` in `/api/system`, `aecBlocks` counts processed blocks and `aecResync` counts reference realignments after discontinuities. `aecLag` is the matched delay in 16 kHz samples at the last lock, `aecMatch` is a squared correlation percentage and `aecReduction` is the percentage reduction in RMS amplitude of the last processed block. None of these counters proves phrase recognition.
- USB follows the host level and mute. Returning to radio restores the previous local level and mute. The layout B recovery staging step writes only local controls to persistent radio settings.

## Privacy and limitations

Only the local detector consumes microphone samples while waiting. The short inference queue has no network output. In the standard Assist path a fresh buffer begins **after** the trigger. Enabling optional server wake verification uses a separate streaming path with pre-roll. Audio is sent through the existing encrypted ESPHome API to Home Assistant. The selected Assist pipeline determines whether any cloud service is used. A PC recording the USB microphone or a manually started Sendspin microphone share is a separate audio path. Sharing disables the detector.

### Automatic speech detection in B34

Wait for **MIC ON**, then speak normally. A brief answer such as “blue” is enough if the radio can distinguish it from the room noise. Leave about 1.4 seconds of quiet when done. To dictate with longer pauses, hold the lower dial and release it at the end instead.

The local detector looks for six active 10 ms frames within 120 ms after the speaker tail. It estimates the background level again for each turn and uses a lower threshold to keep a word going. A high-pass filter affects only the level estimate. The buffer retains the beginning of the word, including frames from before detection. A pause of about 1.4 seconds ends a turn. If speech resumes after at least 700 ms of quiet before the turn ends, the radio shortens only the middle of the detected pause for Assist. It keeps at least 220 ms on either side. This helps recognition services that split the sentence at a long pause. A single gain factor of up to 8× lifts soft turns before transmission, with headroom based on the peak of the entire buffer. The Muse asks Assist to use the explicit end of this buffered audio and disables the second suppression pass for these turns. Silence expires locally after 3.6 seconds. Continuous input reaches a hard stop at 12 seconds. These limits apply to an automatic local capture, including a requested follow-up. They do not change push-to-talk or server-managed endpoint detection.

Run the host tests in [wake_test.cpp](../../../../recovery/lab/wake_test.cpp). Set MUSE_TEST_QUIET_REPLY=1 alongside MUSE_TEST_FOLLOW=yes in the encrypted Assist simulation to check that a quiet reply with a one-second pause reaches the server intact.

This is keyword spotting. Free-form speech recognition still runs in Assist. B30 uses an 80-tap prewhitened normalized least mean squares (NLMS) echo canceller for wake detection. If the delay is unknown or subtraction increases block energy, the detector receives the original microphone block. Loud music can still mask the voice. If this happens, turn down the radio or hold the station knob to speak. Speaker level, room noise, microphone placement and accent matter. The local Stop model is [experimental](https://github.com/OHF-Voice/micro-wake-word/releases/tag/stop-20241016.2). Do not use any wake word as authentication.

## Implementation and provenance

The [RaspiAudio voice-activated dove](https://github.com/RASPIAUDIO/voice-activated-dove/tree/272e901ac915f360bb80b80ad7574213e67da774/firmware/main) provided the ESP-IDF component versions and 16 kHz frontend recipe. Its 10 ms feature step, 30 ms window, 40 bands and three frames per inference fit these four models. The Muse reuses its clock-following microphone reader, resamples once and runs inference outside the audio callbacks. The worker shares one frontend between the selected keyword and optional Stop. Each model gets a 40 KiB PSRAM arena when first used. The missing-frame counter is exposed as `ha.wakeDrops` in `/api/system`.

[ESPHome model collection](https://github.com/esphome/micro-wake-word-models/tree/40ff33f57f8fc6ad71a75ef085abbf742495b225/models/v2) provides the three wake models and their manifests. See LICENSE and NOTICE here. [Kevin Ahrendt's Stop model](https://github.com/OHF-Voice/micro-wake-word/releases/tag/stop-20241016.2) is a separate release. Short words that sound similar can cause false triggers. In synthetic tests even “top” and “stock” triggered the Stop model. Its playback action is opt-in. CMake verifies each file before embedding it. These files are local, with no model downloads at boot.

## Reproduction

See the [B38 echo filter and same-room tests](../../../../recovery/B38.md#same-room-test-against-the-published-esphome-radio) for the 44.1 kHz and 48 kHz capture paths, the Realtek and UMIK-1 setup and the limits of the measurements.

Build with `python edition/recovery/prepare.py F:/mb29 30` from the project root using a short private build path. In `edition/recovery/lab`, compile `wake_test.cpp` and `assist_test.cpp` separately with C++17 and include directories `../../targets/muse-radio/RadioV01` and `../../targets/muse-radio/network_audio_components/muse_wake`. Use the isolated `duplex_sim.py` setup from the Assist lab. Set `MUSE_TEST_WAKE` to an absolute path pointing at a raw mono 16 kHz signed little-endian 16-bit synthetic “Hey Jarvis” sample with a second of leading silence. Use fresh lab directories for each run. The wake co-simulation uses GPIO48, a synthetic request tone and throwaway keys. The regular Assist tests run with the variable unset.

For a synthetic test with eSpeak NG and SoX in WSL, set the path and generate a sample in your lab directory. Pick a fresh working directory before starting each test so the trigger file is absent.

```bash
export MUSE_TEST_WAKE="$PWD/hey_jarvis.pcm"
espeak-ng --stdout -v en-us+f4 -s 180 "hey jarvis" | sox -t wav - -r16000 -c1 -t s16 "$MUSE_TEST_WAKE" pad 1 0.05
```

Use the lab mode `assist` for the wake test. Optionally select model 1 or 2 with `MUSE_TEST_WORD` and supply the matching phrase. To test Stop, set `MUSE_TEST_WAKE` to a matching Stop clip and use `MUSE_TEST_STOP=1` with `assist` or run mode `wake-pause` against the simulated Sendspin server. Mode `pair-usb` checks the USB settings route when `MUSE_TEST_WAKE` is set. Unset the test variables to exercise normal push-to-talk.
