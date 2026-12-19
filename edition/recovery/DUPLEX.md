# Muse Radio S3 · Sendspin Duplex

Included in B28 after the B27 evaluation. For voice commands, follow the [Assist guide](VOICE.md) and leave live sharing off.

The player advertises a single live input as well as a loudspeaker. Choose the signal on the radio. Choose where to hear it in Music Assistant. Both directions can run at once.

## Share an input

1. Pair the radio with a Sendspin server supporting the source role. Check **System → Sendspin Duplex** for **Off · ready**. Starting or reconnecting leaves sharing off.
2. On the regular playback screen, hold the physical **✓ CHECK** button for about two seconds and release before five seconds. Five seconds still opens setup.
3. When the orange selector appears, press **1** to send audio from the PC's USB output, **2** for the microphone input, or **3** to cancel. Choose within 12 seconds. For USB, select the Muse as the computer's speaker and start playback.
4. In Music Assistant select a **different speaker** as destination. Open [Live sources](https://www.music-assistant.io/player-support/sendspin/) and play the Muse input. A red **LIVE MIC** or **LIVE USB** banner indicates that PCM is being submitted for transmission. Orange means armed. Confirm that the destination actually plays audio.
5. Tap **✓** to stop sharing locally or click **Stop sharing** in System. Try another remote start. Sharing requires fresh consent on the radio. Normal CHECK source switching resumes after sharing stops.

**Microphone privacy** — The local volume and speaker mute do not mute the outbound audio. Stop sharing to end the transmission. Keep the Muse out of the receiving group, especially with a microphone. No echo cancellation is provided. USB shares audio sent to the device by the PC, including any PC notifications. The feature does not send the local mix or the radio station.

## Implementation

- `RadioV01/RadioV01.ino` consumes the debounced ADC events for the selector. The serial preset command, remote control and web settings cannot arm an input. An idle selector closes after 12 s. An armed input expires after 90 s without a first write, or 4 s without further successful writes once started. Closing an active source, losing the trusted connection or restarting also clears sharing.
- `network_audio_components/sendspin_sink/include/MuseDuplex.h` owns the volatile state. `sendspin_sink.cpp` links the source to the same paired client as the player. The server must issue a new start after local selection. Audio goes to a bounded 200 ms ring in PSRAM as 20 ms frames, stereo PCM16 at 44.1 kHz. A busy producer drops data instead of blocking speaker playback.
- `RadioV01/UsbAudioService.cpp` taps USB speaker packets before output arbitration and gain. Microphone capture shares the ES8388 reader and rate conversion with the USB microphone. When USB is not polling, the monitor drains the ADC. The playback clock remains in charge. The initial 200 ms of microphone capture are discarded.
- `sendspin_lib/src/source_role.cpp` enforces local permission on start and while draining the source. It reports the current signal in client/state and omits the obsolete source support object. USB signal indicates recent host packets. Mic signal indicates an armed mic. Neither detects speech.
- `MuseSystemPage.h` and `MuseSystemWeb.cpp` expose state via `GET /api/system` → `duplex`. POST form `duplex=off` to `/api/sendspin` stops sharing. Requests to arm an input receive HTTP 403. The firmware counts submitted sample frames and rejected ring writes. These counters do not measure end-to-end network loss. `recovery/stage.py` leaves the footer available during sharing.

## Reproduce the local checks

From the repository root with the [edition toolchain](../../AGENTS.md) installed, run the following in a fresh staging directory.

```sh
python -X utf8 edition/recovery/prepare.py F:/mb28 28
g++ -std=c++17 -Wall -Wextra -Werror \
  -Iedition/targets/muse-radio/network_audio_components/sendspin_sink/include \
  edition/recovery/lab/duplex_test.cpp -o /tmp/duplex-test
/tmp/duplex-test
```

For integration tests use Linux with user namespaces and TAP, esp-emu 1.4.0 with matching co-simulation tools including the Muse USB fixtures, Python 3.12 and aiosendspin 12.1.1. Set absolute paths for LAB (contains esp-emu-1.4.0-x86_64-unknown-linux-gnu and esp-emu-src), WEB (S3 bootloader and boot_app0), BUILD (build-b/muse_radio_squeezelite), and SEED (synthetic Lab FM LittleFS from the [Recovery bench](README.md)). Use a disposable working directory per run. Do not distribute any emulator images, pairing data or raw device logs.

```sh
bench="$PWD/edition/recovery/lab"
for input in mic usb mic-usb; do
  out=$(mktemp -d)
  (cd "$out" && unshare -Urn "$VIRTUAL_ENV/bin/python" -u "$bench/duplex_sim.py" \
      "$LAB" "$WEB" "$BUILD" "$SEED" "$input") || exit 1
done
```

The test drives the physical ADC ladder in simulation and uses synthetic tones. It pairs a fresh server in an isolated network and compares the PC, microphone and I²S waveforms. The guest clock is the reference for scheduled playback.

## Results and remaining checks

Tested with the local layout B player, 4,162,528 bytes, leaving 1,080,352 bytes of the 5 MiB application partition. SHA-256 `788ef6792c51ea63e37dc62ef86c9ca273dead61a5b345c3aa351399e298d42b`.

| Scenario | Recorded evidence |
| --- | --- |
| Secure server, strict compliance | aiosendspin 12.1.1 negotiated player, metadata, artwork and source v1. The source stayed off after pairing, a web request to enable was rejected, and an unsolicited server start yielded no audio. |
| Microphone with independent playback | The server measured 440 Hz while the virtual DAC reproduced a 1,200 Hz downlink. The physical CHECK input stopped transmission, with fresh start blocked. |
| USB with independent playback | The server measured 1,000 Hz while the virtual DAC reproduced 1,200 Hz. The PC received a 440 Hz microphone signal. The serial configurator identified `muse-s3`. The web stop worked and a fresh start stayed blocked. |
| USB and microphone together | With the PC receiving USB microphone audio and sending its own tone, the paired server recovered the mic near 440 Hz, the PC captured 440 Hz and the DAC played 1,200 Hz. CHECK stopped the mic. The CDC identity probe passed. |
| Playback | FLAC 48 kHz, clock locked. All four strict runs reported zero short writes, zero buffer events and zero rejected capture blocks. These are brief tests. |
| Radio controls | Emulated B26 infrared regression suite on B27 passed all 13 status checks including volume, mute, radio/USB and presets. Chrome headless tested the System panel against mocked status and requests. |
| Host tests | 200 input-control cycles including expiry, disconnection, cancellation and counter wrap. Source handovers, mic conversion, 10,201 volume transitions, 101 USB gain levels, EQ, loudness, remote and 43 LMS screen comparisons passed. |

During transitions between USB at 44.1 kHz and playback at 48 kHz, the USB microphone driver logged one short read per run with the USB host attached. The captured PC input contained a single zero-filled interval of 185 frames (4.2 ms) in the two USB-source trials and 441 frames (10 ms) in the shared-mic trial. The player reported no underruns at the sampled times. Treat the mic transition as an open listening test. For comparison, the same simulated PC and 48 kHz Sendspin playback without any source role on B26 (application identical to the release asset) produced one 185-frame gap and one 441-frame gap. This reproduces the symptom without duplex. The bench does not establish a hardware cause or audible severity.

## Physical follow-up · 19 December 2026

**Unit and firmware.** The Muse S3 on the bench was still on B24. Its B partition table and B24 application matched the saved copies. Entered the bootloader over native USB, verified the S3 identity on UART, wrote only the B27 application above at 0x300000 and verified the contents against the binary with esptool. Booted B27 on the existing Recovery. Preset 3 (FIP), volume 44 and both existing pairing entries were present immediately after boot.

**Server scope.** The office Music Assistant installation was 2.10.14. Its Sendspin manifest lacks the audio source capability. The radio tests used the [2.11.0 provider](https://github.com/music-assistant/server/tree/2.11.0/music_assistant/providers/sendspin) in a local Python 3.14 environment with aiosendspin 14.0.0, strict protocol validation, the existing bench identity, a private queue and an in-memory PCM analyzer. The test exercised real encrypted Wi-Fi transport and the provider’s source selection, capture bridge and PCM output. It did not use the office dashboard or another physical destination speaker. No microphone recording was saved.

- **Discovery and consent.** The provider returned one input named Line-in. The Muse negotiated player, metadata, artwork and source v1. A server selection before local approval produced no audio.
- **Local USB.** Windows WASAPI played a 673 Hz test through the Muse at 44.1 kHz and captured the microphone at 48 kHz. The probe detected the tone in 67 of 70 input blocks. The USB settings API returned B27 while audio was active. Windows selected volume 50. Radio playback resumed. A later connectivity loss and uptime reset occurred before the source tests. The reset cause is unknown.
- **Front button 2.** The provider received 44.1 kHz stereo PCM16 from the real microphone while the radio decoded an independent 48 kHz FLAC stream. The analyzer found the 937 Hz speaker tone in 164 microphone blocks. The display state returned to off after server stop. 362,061 frames were submitted with one rejected block observed by the end. Both playback snapshots showed zero short writes and zero buffer events.
- **Front button 1.** With different tones in each direction the provider detected the 673 Hz PC tone in 225 of 302 analyzed blocks, and the 937 Hz downlink was never the dominant frequency. Both snapshots confirmed 48 kHz FLAC playback alongside 44.1 kHz PCM16 transmission. Zero short writes and zero playback buffer events at those snapshots. The submitted counter reached 350,948 frames. Rejected blocks went from zero during the two snapshots to 16 by the final reading. The USB monitor also reported one underrun at the end of the PC tone. These measurements confirm signal routing, not gapless performance. An instrumented endurance run is still needed to separate live drops from teardown.

**End state.** Both server stops closed the capture role. Disconnected the temporary test provider and verified over USB that sharing is off, both pairing records remain, and FIP / preset 3 is playing AAC at 48 kHz with the initial level of 44 restored via the linked volume control. No restart during the two duplex tests. Only this bench unit was updated. The OTA feed, web installer and office server settings are unchanged. This test player is for layout B only. The previous B24 player was verified against its backup before flashing.
