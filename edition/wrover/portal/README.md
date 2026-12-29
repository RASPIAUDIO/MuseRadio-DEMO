# WROVER settings · MnCast B69 and emulator profiles

Use the original ESP32 UART profile for Muse Luxe, Muse Proto and MnCast. The settings page is self-contained and uses the same controls when opened over Wi-Fi or through the serial configurator. The UART bridge carries settings only. There is no native USB playback or capture on these profiles.

## B70 · MnCast pairing

Under **Bluetooth audio**, **Allow pairing automatically** is on by default. Choose the **MnCast-XXXX** name in the Bluetooth settings of the phone or computer. Bluetooth Classic does not require the six-digit Sendspin code. Nearby devices can connect without a PIN while the input is free. Only audio playback takes over the output.

- At startup, the OLED briefly shows the name and then returns to the player. **Show name on display** shows it again for ten seconds. Discovery remains available without keeping the OLED or LED in pairing mode.
- To limit discovery, turn off **Allow pairing automatically**. This choice survives a restart. It leaves an active connection in place. Choose **Disconnect** to end it. **Pair for 2 minutes** is available for future connections.
- Re-enable automatic pairing to make the receiver visible whenever it is disconnected. Disconnecting alone does not turn off automatic pairing.
- For Music Assistant, request Sendspin pairing. Read the six large digits from left to right, including any leading zero. The same code can be viewed temporarily under **Sendspin → Show code** over USB only.

In B70, `bluetooth.automatic` reports the saved choice. Actions `auto-on` and `auto-off` use the Bluetooth command transport. The firmware stores only the discovery preference in `mw64/bt_auto`. ESP-EMU uses an explicit opt-out because it lacks a Bluetooth controller. The receiver callbacks and OLED layout have separate host tests in `lab/test_bt_callbacks.py` and `lab/test_mncast_pairing.cpp`.

## B69 · Bluetooth audio on MnCast

Open **Bluetooth audio → Pair for 2 minutes** in USB or Wi-Fi settings. Select the OLED name on the source device and play a track. The same window is required for a later reconnection. **Disconnect** also closes an unused pairing window.

The page sends `bluetooth` commands `pair`, `close`, `prev`, `play`, `pause` and `next` through the same settings transport. The `bluetooth` object in `/api/system` describes the link. Inspect `audio.source` to distinguish a connected sender from an active stream. Station volume stays independent of the last accepted Bluetooth level, which lasts until disconnect. [Receiver details and test commands](../lab/B69.md)

## Connection

- The virtual bench seeds the `mw64` NVS namespace with test-only `ssid` and `pass` strings. Using blank NVS starts a setup access point named `MuseLuxe-XXXX`, `MuseProto-XXXX` or `MnCast-XXXX`. The last four hex digits come from the Wi-Fi address.
- The setup network uses the same setup password as Muse Radio, `museradio`. Open `http://192.168.4.1/` in an isolated test network. If the stored network is unavailable at boot, setup starts after about 24 seconds.
- Submit a network name and password. The driver tries the connection in RAM and only writes the profile after a new IP address arrives. If the attempt times out, the player retries the previous profile. Successful connection closes the setup AP. Open the new local IP or stay connected over serial.
- The UART uses 115200 baud and the [shared Improv parser and HTTP transport](../../common/serial/). It reports the `esp32-wrover` profile. The [USB configurator](../../web/SerialConfig/) loads `/` and forwards the page's requests through the existing WROVER allowlist.
- To pair a screenless player, request pairing in Music Assistant, then open the serial settings page and click **Show code** under **Sendspin**. The code clears from the page after ten seconds. Wi-Fi clients cannot retrieve this code. No pairing token or Wi-Fi password belongs in status, logs or screenshots.

## Muse Proto controls

Open **Now playing** to check the station, adjust volume or choose a preset on this screenless player. The board has one button. Tap to pause or resume the station, or to leave a network source. Hold for one second to advance to the next preset. Volume zero mutes the PCM output and disables the amplifier. Restoring a positive volume during playback enables it again.

## MnCast audio output

Open **Now playing → Audio output** in Wi-Fi or serial settings. Select **Analog (DAC)** for the default analog output or **Optical (S/PDIF)** for an external digital receiver. One output plays at a time. The selection is saved immediately, but the **Active now** indicator only changes after restart. Select the current output again before restarting to cancel a pending switch. Muse Luxe and Muse Proto have no optical selector.

The `optical` boolean in status reports the saved choice (`mw64` NVS key `optical`, default false). The separate `optical_active` boolean reports the current output. Both fields are specific to MnCast.

## MnCast status light · B66

Start the MnCast normally. Open the local Wi-Fi page, or choose **MnCast · ESP32-WROVER** in the USB configurator and select **Open settings over USB**. The serial port carries settings only. Use **Now playing → Status LED**. Release the slider to save immediately. The default is 10%. Set it to 0 to switch off the indicator in every state. Volume and optical output are independent.

| Color | Meaning |
|---|---|
| Blinking orange | Connecting to Wi-Fi or waiting for setup |
| Green | Internet radio |
| Blue | AirPlay |
| Purple | Sendspin |
| Cyan | LMS |
| Red | Audio initialization failed or the station is retrying |
| Pulsing white | Checking for updates or preparing to restart into Recovery |
| Off | Paused, or brightness set to 0 |

The WS2812B on GPIO22 uses a separate RMT channel from the IR receiver. The player controls it until restart. Recovery and the ROM serial bootloader run independently. The stored percentage is `mw64/led`. Read `led`, `led_ready`, `led_state`, `led_rgb` and `led_frames` via `/status.json`. RGB is the last submitted 24-bit color, not a sensor reading. Write `led=0…100` on its own to `/api/sound` or send `action=sound&led=10` to `/config.json` through the USB bridge.

## Check for a firmware update

On [MnCast B75](../B75.md), a signed update check runs after 45 seconds of stable Wi-Fi and then every 24 hours. A failed check is retried in an hour. When the OLED offers an update, click the knob to review, then click again to confirm or turn to postpone. The steps below also work if you miss the alert. B74 users start here to get B75.

Use the production installer for real devices. The [Recovery experiment](../ota/) uses disposable ESP-EMU images. Never flash a lab partition table onto an existing player.

1. Connect the player to Wi-Fi, even when using the serial configurator. Open **Firmware update** and check the installed build number.
2. Select **Check GitHub**. This requests a check from the player. The browser only reads local status while waiting. The page shows the current build, an error, or an available build and its download size.
3. Select **Review**. Check the build number, then choose **Cancel** to keep playing or **Install B…** to approve that exact build. A change to the offered version cancels a pending confirmation.
4. Playback stops during installation. Keep power connected. Reopen settings after the restart and verify the installed build number.

On a single-player layout the controls are disabled. This layout would first require a one-time wired migration to add Recovery. The [migration tools](../migrate/README.md) and [assembler](../ota/host/README.md) build disposable emulator images only. Opening the page, checking and reviewing never install anything.

## Requests

Use a local IP for the HTTP Host field. Writes require `X-Muse-Settings: 1` and form-encoded fields. The serial proxy supplies the header. Each row describes two equivalent routes.

| Action | Wi-Fi API | Serial page alias | Fields |
|---|---|---|---|
| Read settings | GET `/api/system` | GET `/status.json` | None |
| Volume | POST `/api/sound` | POST `/config.json`, action=sound | volume=0–100 |
| Sound profile | POST `/api/sound` | POST `/config.json`, action=sound | profile=0 flat, 1 balanced, 2 warm or 3 speech |
| MnCast audio output | POST `/api/sound` | POST `/config.json`, action=sound | optical=0 analog or 1 optical. Send separately from volume and profile. Restart to apply. |
| Tune | POST `/radio/pick` | POST `/config.json`, action=pick | preset, zero-based |
| Pause or resume | POST `/radio/pick` | POST `/config.json`, action=pick | active=0 or 1 |
| Replace station | POST `/radio/save` | POST `/config.json`, action=save | preset, name (48 bytes), HTTP(S) url (256 bytes) |
| LMS | POST `/api/lms` | POST `/config.json`, action=lms | enabled=0 or 1, server (optional hostname or IPv4). Restart the player to apply. |
| Wi-Fi | POST `/wifi/save` | POST `/connect.json` | ssid and pass |
| Multiroom when available | POST `/config.json` | POST `/config.json` | action=group, command=scan, cancel, stop, share, route or discover. Supply index for share (0–4), route (0 both, 1 left, 2 right) or discover (0/1). Share also requires peer, the matching player label. |
| Temporary Sendspin code | Denied (403) | POST `/config.json`, action=pairing | 409 when no pairing is active |
| Manual GitHub check | POST `/config.json` | Same | action=update-check |
| Confirm offered build | POST `/config.json` | Same | action=update-install, version=65 for B65 |

## Page test

From the edition folder, run `node wrover/portal/test-page.cjs` with Chrome and `playwright-core` installed. This headless test uses synthetic data and the real serial iframe runtime. It exercises all three models over Wi-Fi and UART at 360 px, including form encoding, playback, station edits, volume, profiles, MnCast optical selection across simulated restart, LMS, Wi-Fi, Multiroom controls and the pairing code display timeout. It also checks all seven update states, offline handling, cancellation, stale offers and version-specific confirmation. Use the [firmware emulator](../lab/) to test the actual API and serial frames.
