# Muse Luxe B67 · Home Assistant Assist

This firmware targets the ESP32 WROVER Muse Luxe with the ES8388 microphone input. It starts with the microphone **off** on first installation. Existing stations, volume, LED brightness and Wi-Fi settings use their original storage. The new mode and device-specific pairing key use a separate `luxe-ha` namespace.

## Set up the speaker

1. Connect the Luxe to Wi-Fi and attach its USB data cable. Open the USB configurator, select **Muse Luxe** and open the device settings.
2. Under **Home Assistant**, select **Hold Play to talk** and press **Apply**. The second option, **Hold Play + local Hey Jarvis**, adds hands-free activation. The selection persists across restarts. Choose **Off** and apply to disable the microphone and the Assist connection.
3. Use **Show pairing key** over USB. The key disappears from the panel after 30 seconds. Keep it private.
4. In Home Assistant, go to **Settings → Devices & services → Add integration → ESPHome**. Select the discovered Luxe or enter the speaker IP and port `6053`. Enter the device's encryption key. Select a voice pipeline with speech recognition and speech output. No Home Assistant long-lived access token is required on the speaker.
5. Look for **Assist ready**. Wi-Fi settings show status only. Changes to the microphone and access to the key require USB.

## Talk

| Action | Result |
|---|---|
| Tap PLAY | Normal playback control. A tap during a voice turn requests cancellation. |
| Hold PLAY for about half a second | Wait for cyan, speak and release to send. Keep the whole command under 15 seconds. |
| Say “Hey Jarvis” in hands-free mode | Wait for cyan, ask a short question and pause. The device detects the end of the phrase. |
| Watch the LED | Cyan during capture, pulsing purple while waiting, yellow during the reply. A minimum indication is used during an active turn even when normal brightness is zero. |

During a command, the speaker silences the current program locally. A live station continues in the background. After the reply you hear the current point in the stream. A stopped radio stays stopped. For initial tests use a moderate listening level.

## Privacy and limitations

- The local detector processes short microphone frames on the ESP32. Only a command following an activation is sent to the paired Assist client, over the encrypted ESPHome API. The command is buffered in PSRAM and cleared after transmission or cancellation.
- The selected Home Assistant pipeline determines whether command audio or text is processed by cloud services. Choose a fully local pipeline to keep processing at home.
- No command is taken without a subscribed client. Local wake detections may still be counted while waiting for Home Assistant. Disable the microphone over USB when you do not need it.
- Updates and active Multiroom suspend voice capture. This build supports one Assist client and one local wake word. The wake model needs a contiguous 28 KiB arena. Check the USB status if wake detection becomes unavailable.
- In `/api/system`, `assist.ready` indicates an encrypted subscription. `wake` indicates an armed detector, `hits` counts detections and `ptt` counts accepted holds. `sent` counts mono samples, `replies` counts drained response streams. The counters do not prove acoustic audibility or transcription accuracy. Fault 1 indicates an inference or model failure.
- During playback the detector uses higher sensitivity. It returns to normal sensitivity about 350 ms after the last program audio block. Wait for cyan before asking the question. With loud music the detector may miss the wake phrase. Hold PLAY as a fallback.
- The Luxe profile uses a shorter echo filter. If inference falls 100 ms behind, it stops feeding the echo reference and switches to local speech windows (`lite`). A rise in level opens a window that includes up to 440 ms of earlier sound. Only the local classifier sees this history. A level change alone cannot start a request. Reapplying the USB setting or rebooting re-enables the filter.

## Debug playback and detection

Read `/api/system` before and after each request. Compare changes in counters within one boot.

- In `assist`, check `sensitivity` (2 during playback, 0 at rest), `windows`, `pending`, `windowPeak`, `queuePeak` and `restarts`. The 416-frame history lives in PSRAM. In lite mode a high-pass filter reduces low-frequency leakage into the detector. A second onset during inference can extend the listening window. The filter leaves the command and speaker audio unchanged.
- The sender wipes command samples as it copies each packet. If the server ends the turn early, the playback path can resume while the remaining samples are erased. `cleared` includes discarded samples, so it can exceed `sent`. The peak durations of the reply mix and erase operations appear in `mix_us` and `clear_us`.
- In `audio`, compare `radio_missing_buffers`, `buffer_events` and `radio_max_interval_ms` around the end of the reply. A large input buffer does not rule out a late output callback.

## Reproduce the bench

Use the existing WROVER build environment and a fresh staging directory outside the checkout. From `edition` run

```sh
python -B wrover/lab/luxe.py /path/to/luxe67 --version 67 --bluetooth --public wrover/ota/luxe-release.der
```

Only the verified **player** from `build/wrover_lab/firmware.bin` fits an existing Luxe Recovery layout. The virtual image and combined factory image have different offsets and are **emulator only**. Never use those to update a physical speaker.

The voice regression uses a disposable Home Assistant Core instance inside an isolated Linux network namespace. Set `MUSE_HA_CORE_PYTHON` to its Python interpreter. Use a synthetic 16 kHz mono PCM WAV containing just “Hey Jarvis” and the ESP-EMU Python environment.

```sh
unshare -Urn python -Bu wrover/lab/smoke.py \
  --image /path/to/luxe67/emulation/muse-luxe/virtual-4M.bin \
  --board muse-luxe --output /tmp/luxe67-voice --radio-only \
  --voice /path/to/hey-jarvis.wav --voice-slot 1
```

The fixture exercises the physical PLAY GPIO in the emulator and feeds a test signal after the keyword. Core pairs through its ESPHome integration. A controlled STT fixture maps incoming samples to a time query and a TTS fixture produces a 660 Hz reply. The test checks the reply in I²S, return to the 997 Hz radio stream or continued stop, and microphone shutdown. No household installation participates.

To reproduce a wake phrase arriving while the classifier is busy, run the following from `edition` with NumPy and g++ available. Repeat with delays from 1000 to 4500 ms in steps of 500 ms. Feed the resulting WAV file to the emulator with `--voice` to exercise the actual model.

```sh
python wrover/lab/luxe_window.py /path/to/hey-jarvis.wav /tmp/replay.wav --overlap --delay-ms 1000
```

The host test runs the firmware's window selection code with a worker consuming one frame for every two received. It checks that the phrase survives the backlog and the queue drains without an overflow. Correlation is a measure of waveform retention, not a recognition rate.
