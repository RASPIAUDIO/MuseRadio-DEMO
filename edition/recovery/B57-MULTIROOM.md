# Multiroom on the Muse Radio front panel

Use two Muse Radios running B57 on the same trusted Wi-Fi network. This experimental feature shares one internet station or USB audio with a second radio. The first radio runs the Sendspin server. Only the first radio needs the station URL. Set a comfortable volume on **both** radios before starting.

1. On the first radio, start a station. Hold **✓** until **Settings** opens. Turn the lower dial to **Multiroom** at the bottom of the list. Click the dial and choose **Create group**. Keep the screen open and note the group name.
2. On the second radio, open **Settings → Multiroom → Join group**. Turn the lower dial to the matching group and click. The first radio will now see a request from the name shown on the second display.
3. On the first radio, select that radio and click **Accept**. For a new pair, the second radio displays a temporary six-digit code. Turn the lower dial on the first radio to pick each digit and click to advance. Press **3** to go back one digit. A remembered pair skips this step.
4. Look for **Sharing** and **Listening**. Tap **✓** to close the menu and keep playing. Each radio has its own volume. Muting the sender can leave the other radio playing.
5. To end the session, open **Settings → Multiroom** and choose **Stop sharing** on the first radio or **Leave group** on the second.

If the list stays empty, keep both screens open. Check that the player has Sendspin enabled and both units are on the same IPv4 subnet. Guest Wi-Fi and client isolation can block discovery. Start over if the invitation expires. The [USB and Wi-Fi setup](../../README.md#play-on-two-muse-radios) remains available.

Only the program audio is shared. The sender suspends local wake word detection during playback and restores the previous setting when the group ends. This feature is independent of **Actions → Sendspin share**, which is used for sharing an input with an external server.

## Implementation notes

- Discovery runs only while setting up a group. UDP 48928 carries a temporary invitation and a unicast request with the player's public Sendspin ID. Source addresses come from the packet. The sender checks the ID against the connected client. Discovery never sends the pairing code or the pairing token.
- The outbound connection to the player uses TCP 8928 and native Sendspin pairing. Pairing grants playback only. A change of source, loss of the player or a stop request ends sharing.
- The UI test is [lab/multiroom_test.cpp](lab/multiroom_test.cpp). The two-guest transport test uses [lab/b56_pair.py](lab/b56_pair.py) with the B57 application. Use synthetic fixtures inside an isolated network namespace.

## Bench results

| Check | Observation |
|---|---|
| Two emulated ESP32-S3 radios, separate virtual networks bridged for the test | First-time pairing, leaving from the player, reconnecting without typing a code, and stopping from the sender all passed using simulated dial events. |
| Digital alignment, speech fixture at 48 kHz | Seven matched windows per session. Median absolute lag was 1.58 ms and 0.79 ms respectively. The largest observed lag was 2.92 ms. These are digital measurements in emulation. |
| Real sender with temporary USB dial controls and a real-time simulated player | The player received the broadcast and shared FIP for 57 seconds with no new buffer events or reported sync losses in the repeat run. An earlier run flagged a buffer event before group playback. Wake word detection resumed after Stop sharing. |
| Standard image on two emulators | The original settings API rejected a first connection without credentials. Disconnecting the receiver restored standalone playback and local wake detection on the sender. |
| Standard image on the real sender, existing Wi-Fi settings API | 42.8 seconds of FIP at 48 kHz. No new buffer events, short writes, realignments or receiver sync losses. Internal RAM was about 70 kB before and after the group and 42–49 kB during the test. Local wake detection stayed on during connection, paused during playback and returned after Stop. |

The standard application occupies 5,125,552 bytes and leaves 117,328 bytes in the application partition. The original bootloader, recovery image, Wi-Fi settings and presets were retained. Two physical radios are still needed to check acoustic alignment.
