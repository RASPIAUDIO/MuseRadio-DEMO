# Show a Home Assistant message on Muse Radio

Send a short note such as **Door open** to the bottom of the playback screen. The text is silent. It leaves music, volume and timers alone. Display messages are available from B31. The progress bar shown here was added in [B32](B32.md).

| Before | While the note is visible | After |
|---|---|---|
| ![Pasta timer with 31 seconds left](../docs/guide/b32/before.png) | ![Door open in the footer](../docs/guide/b32/message.png) | ![Pasta timer with 23 seconds left](../docs/guide/b32/after.png) |

*B32 simulator, one continuous countdown. The bar shows elapsed time. The digits show time left.*

## Send your first message

1. [Connect the Muse to Home Assistant](HOME_ASSISTANT.md#connect) through ESPHome. For display messages, the encrypted connection alone is enough. You can leave the microphone off. No Assist pipeline, Music Assistant, Sendspin or separate access token is required.
2. Open **Settings → Devices & services → ESPHome** and select your Muse Radio device. Find **Display message** and copy its entity ID. Look for an entity starting with `text.`. Each radio has its own ID.
3. Return the radio to the playback screen. In Home Assistant, open **Settings → Tools → Actions** (called **Developer tools → Actions** in some versions), choose **Set text value** (`text.set_value`), select **Display message** on that radio and enter **Door open**. Choose **Perform action**.
4. Look at the bottom of the radio screen. The Home Assistant field clears immediately so you can send the same message again.

In YAML mode, replace the example entity ID with your own and run this action.

```yaml
action: text.set_value
target:
  entity_id: text.muse_radio_display_message
data:
  value: "Door open"
```

To dismiss the message early, run the same action with `value: ""`. This also clears any pending text. An active voice exchange or alarm may still occupy the display.

## Try it during a countdown

Find **Timers** for the same Muse. Run the following action first. Then run the message action above while the timer is counting down.

```yaml
action: timer_list.create_timer
target:
  entity_id: timer_list.muse_radio_timers
data:
  name: Pasta
  duration: "00:01:00"
```

The note briefly takes the place of the timer. The countdown keeps running and returns with the current time left. A timer update or alarm may replace the note early. Home Assistant must remain connected to deliver the finish event. The timer chime respects mute and speaker volume.

## Example automation

In **Settings → Automations & scenes**, create an empty automation and switch to its YAML editor. Replace both example entity IDs before saving. This example sends a single message when a door that was closed opens.

```yaml
alias: Show front door on Muse Radio
triggers:
  - trigger: state
    entity_id: binary_sensor.front_door
    from: "off"
    to: "on"
actions:
  - action: text.set_value
    target:
      entity_id: text.muse_radio_display_message
    data:
      value: "Front door open"
mode: single
```

## Timing and troubleshooting

- **Keep it short.** Use a single line of up to 240 UTF-8 bytes. Accents and emoji can take several bytes. Longer notes scroll. Display time depends on length, from about 6 to 35 seconds. There is no duration field.
- **Missing text?** Verify the device is online, check the selected radio and leave setup, details or browsing screens. A new message can replace the last one. During speech, only the most recent pending note is kept.
- **Need to hear it?** Use a [spoken announcement](B31.md#announce-a-message-over-music) instead. Use display messages for noncritical information.
- **Privacy.** Anyone nearby can read the screen. The radio keeps the text in RAM and omits the content from its status response. Home Assistant may retain action data in automation traces. Avoid sending secrets.
