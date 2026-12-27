# Muse Luxe B67 · Bluetooth audio

This firmware turns the ESP32 WROVER Muse Luxe into a Bluetooth Classic speaker. It uses the MnCast B69 receiver with the Luxe buttons, LED and B66 Assist integration. The speaker accepts one audio source over A2DP using SBC at 44.1 or 48 kHz. Calls, microphone streaming over Bluetooth and transmission to wireless headphones are outside this profile.

## Play from a phone or computer

1. Start the Luxe and release all buttons. Hold **+ and − together for two seconds**. The LED flashes sky blue if its brightness is above zero.
2. Select **Muse Luxe-XXXX** in the Bluetooth settings of your phone or computer. The last four characters identify the speaker. You have two minutes to connect.
3. Start playback. The radio keeps playing until audio arrives. The LED turns steady sky blue during Bluetooth playback. An incoming high volume is capped initially. Start at a low level.
4. Pause on the phone to return to the previous radio station if it was playing. If the phone keeps sending silence, tap **PLAY** on the Luxe. To disconnect, hold **+ and −** together again. Reopen the pairing window to reconnect.

| On the Luxe | During Bluetooth playback |
|---|---|
| Tap − or + | Adjust speaker volume |
| Hold − or + individually | Previous or next track on compatible players |
| Tap PLAY | Stop listening to Bluetooth and release the output |
| Hold PLAY with Assist enabled | Push to talk |

You can also open **Bluetooth audio** in the USB or local Wi-Fi settings. Use **Pair for 2 minutes**, then select the displayed name. You can cancel discovery, disconnect or use the playback controls. Track title, artist and remote control depend on the phone's AVRCP support. A Bluetooth connection never enables the microphone. Configure Assist over USB as described in [the voice guide](LUXE-B66-ASSIST.md).

## Compatibility

- Discovery is off at boot. Only open pairing when ready to connect. A nearby device can connect during that window without a PIN. If initialization fails, restart the speaker before retrying.
- AirPlay, Sendspin and LMS have priority over Bluetooth. Restart playback from the phone after a higher-priority source finishes.
- The Luxe can receive a Multiroom stream. Start the group from another compatible player. Hosting a group on the Luxe is excluded from this profile to stay within the existing 3,407,872-byte player slot.
- Bluetooth and Wi-Fi share the radio. In our [physical test](LUXE-B67-TEST.md) a Windows PC streamed SBC at 44.1 kHz and the Luxe returned to FIP at 48 kHz. Bluetooth at 48 kHz was tested with simulated callbacks. We have not verified hands-free activation during Bluetooth playback.

## Reproduce the build

From the edition directory, use a fresh output directory and the Luxe release **public** key. This produces a local player image. Do not write the emulator image to a device.

```sh
python -B wrover/lab/luxe.py ../../luxe-b67 --version 67 --bluetooth --public wrover/ota/luxe-release.der
node wrover/lab/test_bt_portal.cjs
bash wrover/lab/test_mncast_bt.sh
python3 wrover/lab/test_bt_callbacks.py
```

The Bluetooth profile places the wake model arena and its worker stack in PSRAM. The voice-only build retains the B66 internal memory preference. The host tests exercise the firmware with simulated Bluetooth events. The ESP32 bench runs the compiled image with an isolated network and synthetic audio.

## Checks to repeat on your speaker

1. Verify station, volume, Assist mode and LED brightness before and after the player update.
2. Leave the speaker idle for two minutes after opening discovery. Check that the name disappears. Open discovery again and connect only one source.
3. Test 44.1 and 48 kHz, pause, skip, reconnect, volume in both directions and radio restoration. Repeat without Wi-Fi.
4. Try Assist and source changes during Bluetooth playback. Check the Bluetooth drop counter, internal RAM, audio buffers and Wi-Fi reconnection. Leave the microphone disabled unless explicitly enabled by its owner.
