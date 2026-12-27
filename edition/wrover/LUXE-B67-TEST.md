# Muse Luxe B67 · Acoustic check at 35%

A Windows PC sent a synthetic two-frequency test to the Luxe over Bluetooth Classic. Its physical HD Audio microphone measured the sound in the room. No digital loopback, virtual microphones or on-device microphones were used. Only measurements were retained.

## Bluetooth and radio handoff

| Trial | Receiver result | Microphone observation |
|---|---|---|
| 1 | FIP returned after 2.50 s | Alternating 730 and 1,310 Hz peaks appeared in order. The background varied substantially. |
| 2 | FIP returned after 3.01 s | 8 of 18 segments matched. This run alone was inconclusive. |
| 3 | FIP returned after 2.62 s | Native HD Audio capture identified 23 of 24 segments. The two frequencies rose by 20.3 and 14.0 dB relative to their respective off intervals. |

These are observed player return times after the PC stopped streaming, while Bluetooth was still connected. The receiver switched from SBC at 44.1 kHz to FIP AAC at 48 kHz. No Bluetooth drops or playback buffer incidents were reported.

## FIP after automatic return

Four comparisons used the neighboring muted intervals as a local noise reference. Volume transitions were excluded. Values are relative microphone level differences, not calibrated sound pressure levels.

| Trial | Broadband | 300–3,500 Hz |
|---|---:|---:|
| 1 | +5.1 dB | +7.4 dB |
| 2 | +1.7 dB | +4.2 dB |
| 3 | +2.4 dB | +4.8 dB |
| 4 | +2.3 dB | +2.5 dB |
| Median | +2.4 dB | +4.5 dB |

All four comparisons support audible playback after the player returned to FIP. Ambient noise prevents measuring the exact acoustic restart time. This test does not rate fidelity.

## Restoration

FIP selected, volume 0, LED 10%, Luxe microphone off, 18 stations retained. Windows default outputs, endpoint levels, mute states and Bluetooth radio state restored after the Luxe test.
