# B56 · Automatic wake word suspension

The Muse sending audio now pauses local wake word detection automatically while it feeds the embedded Sendspin server. The receiving Muse continues to use its own settings. **System → Services → Play on two Muse Radios** displays **Wake word paused** on the sender if wake was armed. After the session, the normal wake policy applies again. No wake setting is written by group playback.

## Implementation and checks

- [MuseGroup.cpp](../targets/muse-radio/RadioV01/MuseGroup.cpp) uses the existing atomic flag that guards the audio feed. Pairing alone does not suspend detection. All exits from the feed clear the flag before server teardown.
- [MuseHA.cpp](../targets/muse-radio/RadioV01/MuseHA.cpp) clears pending wake events and the detection mask while sharing. A second check in the callback rejects late results. On exit, the radio uses the current wake preference and Assist availability. It never forces the microphone on.
- [The group endpoint](../targets/muse-radio/RadioV01/MuseSystemWeb.cpp) no longer needs a diagnostic argument. The [settings page](../targets/muse-radio/RadioV01/MuseSystemPage.h) uses the same group request over Wi-Fi and USB. A phone-sized headless Chromium test used the firmware page and simulated API responses to check the start and stop controls, status and token clearing.
- The application image is 5,115,152 bytes. This leaves 127,728 bytes in the 5 MiB slot. SHA-256 `c4246da477ce2e7d93e50349b355655a4fd8bfc94c4f52007836d08218b9b5ba`. Only the application at `0x300000` was changed. The previous application and saved data regions were verified before writing. The new image, boot data, NVS and filesystem were verified on the device after writing.

## Two complete ESP32-S3 emulators

[Pair harness](lab/b56_pair.py) · [Output comparison](lab/b56_compare.py) · [Lab instructions](B56.md#repeat-the-lab)

The isolated pair uses a local keyword action when `--jarvis` is requested. This allows detection to run even without a Home Assistant subscription. Tests verify the sender's armed flag, detector suspension, restart and the other player's independent detector. A separate 44.1 kHz test rejected a missing pairing token and restored solo playback and detection after the receiving emulator was terminated.

| 48 kHz trial | Matched windows | Median absolute lag | P95 |
|---|---:|---:|---:|
| Wake enabled, first connection | 13 / 13 | 1.44 ms | 1.83 ms |
| Wake enabled, reconnection | 13 / 13 | 1.60 ms | 1.73 ms |
| Wake disabled throughout | 11 / 11 | 1.19 ms | 3.14 ms |

These numbers compare digital outputs on coordinated virtual clocks. The physical test below measures continuity and the detection state. Measuring the acoustic delay between two real loudspeakers requires two physical radios.

## Physical Muse and software player

The Muse decoded each live station and sent the audio directly to a timed host build of the Sendspin player through a local transport relay. No external music server was required. The player simulated a queued I2S output. Only counters and timing data were collected for endurance. No ambient microphone recording or speech recognition test was used.

A preliminary test opened a fresh connection, then cut the receiver connection on purpose. The Muse returned to solo FIP with detection enabled. The counters rose by two buffer events, fourteen missing radio buffers and six skipped wake frames at initial pairing before disconnection. These changes are recorded separately from the sustained sessions. The earlier [wake comparison](B56-HYBRID.md) used a different binary and separate runs.


## FIP during sharing

The physical sender played FIP at volume 36 with the Balanced profile. The test was stopped on request after just over six minutes. The planned 30-minute FIP and RFI trials were not completed. RFI results in the earlier report apply to the comparison build only.

| Metric | FIP · AAC 48 kHz |
|---|---:|
| Receiver frames at last report | 17,664,065 (368 s) |
| Mean CPU 0 / 1 while sharing | 65.7% / 82.4% |
| Minimum sampled free internal RAM while sharing | 42,323 bytes |
| Free internal RAM after stopping | 70,431 bytes |
| Local realignments / incomplete writes | 0 / 0 |
| New buffer events / missing radio buffers | 0 / 0 |
| Receiver sync losses / jumps / output gaps | 0 / 0 / 0 |

All 71 sharing samples showed the wake preference still armed and keyword detection suspended. Detection resumed after **Stop sharing**. Presets, volume, EQ, Wi-Fi, LMS and USB access were checked again. [Device telemetry](lab/b56_fip.csv) includes the preliminary receiver disconnection and the separate FIP trial. The terminal Off row reflects a requested stop.

Compare this short run with [the earlier tests](B56-HYBRID.md). There is no hour-long stability claim. The sending radio has less internal RAM available while sharing.
