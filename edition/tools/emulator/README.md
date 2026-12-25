# Muse Radio front panel

Choose **Fast UI** to try menus with normal button timing. Choose **esp-emu** to exercise the compiled player, its GPIO/ADC inputs and ST7789 output.

The 1.2-second hold is for B39 and later. B35 and B36 images still need a five-second hold.

## Fast UI on the desktop

From `edition/` on Linux or WSL2, use a graphical session with Tk, g++ (C++17) and a Python environment with Pillow 10 or later.

~~~bash
python -m pip install "Pillow>=10"
python firmware.py menu
~~~

For the first-use tour, run `python firmware.py menu --guide`. Press the lower dial to advance through six examples, turn it to browse or use the numbered buttons. The blue and orange samples cannot start an update. Reopen **Button guide** at the bottom of Settings.

Hold **✓** or the **C** key for 1.2 seconds. Scroll over the LCD or the lower dial. Click that dial or press Enter to select. Use 1 to exit, 2 to select and 3 to go back in Settings. A short tap on ✓ cycles radio, USB and the sample LMS library. Add `--scale 1` for a smaller view or `--settings` to open Settings directly.

The first run compiles the firmware's SettingsMenu, ListViewDraw, UiTheme and LmsBrowser on the computer. Compiled code is cached under `~/.cache/muse-radio`. The panel draws with the firmware font and uses B35 LCD captures for the playback background and controls. The station list and player use local examples, with sample JSON replies for LMS. Settings last for this process only. The preview has no audio, physical radio access, real timers, network, update or persistent storage effects. Switch to full emulation for those firmware paths.

To check the actual mouse bindings, hold duration and rendering latency run `python tools/emulator/check_fast_panel.py` in a graphical session. Timings measure Tk dispatch and redraw, excluding monitor latency.

![Playback](../../docs/guide/b35/playback.png) ![Settings](../../docs/guide/b35/settings.png)

## Full firmware with esp-emu

1. Build the [B50 player](../../recovery/B50.md) with `python recovery/prepare.py F:/muse50 50` from the edition directory, or use the [B41 player](../../recovery/B41.md), the [B40 player](../../recovery/B40.md), the [B36 player](../../recovery/B36.md) or the [B35 baseline](../../recovery/B35.md) and keep its `firmware.bin` and `partitions.bin` together.
2. On x86-64 Linux or WSL2, follow [the lab setup](../../../AGENTS.md) for esp-emu 1.4.0, matching cosim_tcp tools, a Python virtual environment with NumPy, user namespaces and TAP. Use only its tool installation steps. The layout B seed comes from the radio artwork fixture below. Install Tk and enable a graphical session for the window. Automated checks also work without a display.
3. From `edition/` set the paths below. The web directory contains the standard `bootloader.bin` and `boot_app0.bin`. For a Windows build in `F:/muse50` use `/mnt/f/muse50/build-b/muse_radio_squeezelite` under WSL. Choose a new output directory per run.

~~~bash
lab="$HOME/muse-lab"
py="$lab/venv/bin/python"
build="/mnt/f/muse50/build-b/muse_radio_squeezelite"
web="/path/to/webloader/SerialConfig/firmware/s3"
work=$(mktemp -d)
"$py" tools/bench-muse-radio-art.py --seed "$work/stations"
mklittlefs -b 4096 -p 256 -s 917504 -c "$work/stations" "$work/seed.bin"
args=(--lab "$lab" --build "$build" --web "$web" --seed "$work/seed.bin")
"$py" firmware.py simulate "${args[@]}" --output "$work/lcd" --smoke
"$py" firmware.py simulate "${args[@]}" --output "$work/panel"
~~~

The first run opens Settings, selects Connections and exits. B39 also captures the hold hint and Actions page. Check the PASS line, `boot.log` and four 320 × 240 images in `$work/lcd`. The second opens the interactive panel and writes `screen.png`, `panel.log` and `boot.log` under `$work/panel`. Start these commands directly from Linux. They launch the isolated network namespace themselves.

Since B48 the fast simulator also previews **Audio → Acoustic calibration**. The Demo label means the two cuts are examples, independent of any real microphones. Use the [hardware guide](../../recovery/B48.md) for a measurement.

For B50, exercise **Audio → Sound profile** with the lower dial. This records the actual LCD images and checks `profiles.jsonl` against the expected filters and volume. Use a fresh output directory.

```bash
MUSE_SOUND_PROFILES=1 "$py" firmware.py simulate "${args[@]}" --output "$work/profiles" --smoke
```

For B39 through B50, run a separate test of the upper dial with the same synthetic seed and a fresh output directory.

~~~bash
MUSE_B39_BUTTONS=1 "$py" firmware.py simulate "${args[@]}" --output "$work/vol" --smoke
~~~

This test uses simulated GPIO48 and ADC events. It opens audio diagnostics, checks that the footer returns to normal, selects Hey Jarvis, then holds and releases VOL twice. It checks for distinct messages and an uninterrupted boot. Inspect `off.png` and `on.png` to confirm the direction of the change. This does not open a real microphone.

The GUI uses a test library by default. To try your own LMS, append `--lms 192.168.1.10:9000` to the second command with your server address. The panel relays only TCP 3483 and 9000. The virtual player can then affect real LMS playback.

## Controls

In full emulation, the 1.2-second hold uses the ESP32 clock and may take longer on the computer. Press F2 to let the panel time this hold automatically. To open the menu at startup, add `--settings` to the interactive command.

- **Mouse:** scroll over a knob, or click its arrows, to turn it. Press and
  hold the knobs and buttons as on the radio (hold VOL for audio diagnostics,
  hold CHECK for 1.2 seconds for the settings menu).
- **Keyboard:** Up/Down turn the lower knob, Enter presses it; `+`/`-` turn the
  volume knob, `m` presses it; `1` `2` `3` are the buttons, `c` is CHECK.


The first press after the screen turns off wakes it. A 1.2-second hold on CHECK opens Settings. Turn the station knob to move and press to select. Press 1 to exit, 2 to select or 3 to go back.

## More checks

Reuse the simulated image while the panel is closed. Run from `edition/`.

~~~bash
export MUSE_B_IMAGE="$work/lcd/lab.bin"
unshare -Urn "$py" tools/bench-muse-browser.py --lab "$lab" --output-dir "$work/browser"
unshare -Urn "$py" tools/bench-muse-edition.py --lab "$lab" --codec flac --depth 24 --rate 96000 --seconds 6
~~~

The workflow checks the layout, boot files, application digest and synthetic seed before booting. The 8 MiB test image contains Lab FM at `0x210000` and the selected B35, B36 or B39 through B50 application at `0x300000`. It omits the Recovery payload. Never flash this image to a device or use a personal dump as the seed. Use a separate recovery lab to test OTA, power cuts and rollback.

## Wi-Fi setup without a phone

In the fast panel, hold CHECK for 1.2 seconds and select **Connections → Wi-Fi portal**. Press the lower knob for a synthetic list. Use the controls in the [animated guide](../../recovery/B36.md#connect-with-just-the-radio). A valid entry simulates success and returns to playback. The panel never joins a network. Use only dummy inputs.

From the edition directory, run the input tests and regenerate the GIFs with the simulator environment.

~~~bash
g++ -std=c++17 -Wall -Wextra -Werror -Itargets/muse-radio/RadioV01 recovery/lab/wifi_setup_test.cpp -o "$work/check-wifi"
"$work/check-wifi"
"$py" tools/emulator/wifi_guide.py
~~~

For a first-boot hardware emulation, start from a copy of the synthetic 8 MiB Lab FM image above. In its 896 KiB LittleFS partition at 0x210000 remove only the test Wi-Fi credentials (wifi.json and any backup or legacy files). Keep the station fixture. Use a fresh output directory. The smoke sequence uses the virtual dial, GPIO and ADC to enter the test AP password, hold the reveal control, release it and request a connection. The test image and screenshots contain synthetic credentials.

~~~bash
mkdir "$work/first-boot"
MUSE_FIRST_BOOT=1 MUSE_B_IMAGE="$work/no-wifi.bin" unshare -Urn "$py" \
  tools/emulator/emu_live.py --edition "$PWD" --lab "$lab" --out "$work/first-boot" --smoke
~~~
