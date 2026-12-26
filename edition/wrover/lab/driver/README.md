# WROVER driver checks

Run `bash lab/driver/run.sh` from the `wrover` directory with a Linux C++20 compiler and its address and undefined-behavior sanitizers. The test compiles the actual [board code](../../board/Board.cpp) for all three profiles. A simulated clock, GPIO bank, I²C recorder, ADC input and NEC frames replace the external devices. This suite is independent of the full ESP32 emulator.

| Signal | Muse Luxe | MnCast WROVER | Muse Proto |
|---|---|---|---|
| I²S BCLK, WS, data out | 5, 25, 26 | 5, 25, 26 | 5, 25, 26 |
| MCLK | 0 | Unused | Unused |
| Audio output | ES8388 at 0x10, stereo | PCM5102A, stereo | I²S amplifier |
| I²C SDA, SCL | 18, 23 | 18, 23 | Unused |
| Audio gate | 21 high enables the speakers after codec init and when the jack is empty | Software mute on both PCM channels. GPIO33 stays an input | 21 high during playback, low on mute and stop |
| Controls | 32 minus, 19 plus, 12 play | Encoder contact A on 19, B on 32, switch on 0 | 0 active low |
| Indication | GPIO22 RGB source LED, GPIO33 ADC1 channel 5 | SH1106 at 0x3c, 128×64, offset 2, both axes flipped | Web or UART interface |
| Other inputs | 34 low indicates headphones on the legacy profile | 21 NEC remote | Unused |

## Hardware revisions

The [legacy profiles](../../../boards.json) describe a 4 MiB ESP32-WROVER. Confirm the board revision before considering a hardware test.

* **Muse Luxe** uses the legacy active-low jack input on GPIO34. The separate EasyEDA design **LuxeV2.5 mod onoff** uses an 8 MiB WROVER and routes GPIO34 to microSD card detection through R90. Its GPIO27 shares `AUX_DETECT_IO` with C19 and the left jack audio path. Simply switching detection to GPIO27 would treat an audio signal as a digital contact. On a Luxe with 8 MiB of physical flash, or if the capacity cannot be read, the player leaves both of these pins alone. Plugging in headphones will not automatically mute the speakers in this profile. The 4 MiB partition layout is independent of the actual flash capacity. Check the physical board marking before relying on jack switching. The local /api/system page reports flash_bytes, jack_sense and the number of debounced key actions since boot in key_plus, key_minus and key_play. The Luxe battery estimate uses the original 7,000 mV per 4,095 ADC counts including the divider. It never controls playback.
* **MnCast** follows both the schematic and the PCB pad nets in **ManganEse Cast fixed**. U5 pin 9 (GPIO33) goes to U6 pin 10 as `BAT_MONITOR`. The PCM5102A XSMT pin 17 is tied to `3.3VDAC` and R15 holds the DAC regulator enabled. The old `mute=33:0` setting could drive a signal on the expansion header, so this target always configures it as a high-impedance input. The encoder retains the legacy logical A32/B19 direction. GPIO4 reaches LED2 via R20 for optical output.

* **Muse Proto** follows the original 4 MiB I2S-4MFlash profile. In the local reference sketch `MuseProtoFactoryTest/MuseProtoFactoryTest.ino`, lines 52–55 define the I²S bus, lines 77–80 document the button and amp, and line 367 enables the amplifier with a high level. This agrees with the legacy `mute=21:0`. The gain line on 23 is commented out in that sketch. The driver leaves it untouched along with SD detect 34, microphone 35, the optional light strip on 22 and the card interface. No other Proto revision is inferred from this profile.

## Playback

All three boards apply the B64 [volume curve](../../../targets/muse-radio/RadioV01/MuseVolume.h) in software after the group audio tap. Keep the decoder's own volume at 100 so radio and incoming network audio share one gain stage. Positive volume changes use a 256-frame stereo ramp (5.33 ms at 48 kHz). Volume zero, stopped playback and uninitialized outputs silence the entire PCM block immediately. The Luxe speaker enable remains independent of the headphone path.

On Proto a short press toggles radio playback or exits the current network stream. Hold the button for one second to advance to the next preset. A button already held at boot must be released first. Set the volume in the web or serial interface. On Luxe a one-second hold changes minus and plus to previous and next. On MnCast a one-second hold toggles the knob between volume and tuning. The display labels these modes **VOL** and **TUNE**. A short play press or knob click toggles playback.

The host test checks digital silence, the gain curve and ramp, absence of writes on MnCast GPIO33, button bounce and rollover, jack muting, battery sampling without overwriting the source LED, codec initialization failure and speed changes, both encoder directions, NEC command conflicts and changed OLED rows. The Proto test checks GPIO21 at start, play and stop, the single button and the absence of unrelated outputs. Hardware confirmation still requires the physical boards, particularly for jack polarity, analogue gain, ADC readings, LED colour and physical mounting of the encoder and OLED.

## MnCast optical PCM

[Spdif.h](../../board/Spdif.h) converts stereo signed 32-bit I²S samples to a consumer IEC 60958 stream carrying their most significant 24 bits. In optical mode [OpticalTx.h](../../app/OpticalTx.h) uses the player’s transmitter for GPIO4 with two MSB-first 32-bit slots at twice the encoded audio sample rate. The output clock pins remain unassigned to keep this bitstream away from the analogue DAC. Lower source rates use repeated PCM samples before encoding.

The [independent decoder test](spdif.cpp) checks known wire patterns, per-cell transitions, sample order and content, preambles, even parity and all 192 channel-status bits for both channels across uneven chunks. The [Linux consumer audio definitions](https://github.com/torvalds/linux/blob/master/include/sound/asoundef.h) provide the status codes. For silence, pass a null input and continue encoding frames.

The transport test replaces only the [I²S driver](driver/i2s_std.h) and runs the firmware's `OpticalTx.h`. Five logical frames of silence partially fill the first descriptor. The next write times out when the descriptor fills. The test retries with zero, two and finally one free descriptor, reconstructing the audio and status bit by bit. It checks logical PCM byte counts, short preloads and clock selection. An acknowledgement ending inside a logical frame or exceeding the request disables writes until the clock is reconfigured. In addition to native rates, the test covers doubled samples at 16, 22.05 and 24 kHz and quadrupled samples at 8, 11.025 and 12 kHz.

The host suite covers 32, 44.1, 48, 88.2, 96, 176.4 and 192 kHz at the encoder. It cannot establish optical power, transmitter bandwidth, physical bit order at the LED, sustained DMA timing or an external receiver's ability to lock at each rate.
