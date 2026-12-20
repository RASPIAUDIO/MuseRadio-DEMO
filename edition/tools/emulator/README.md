# Muse Radio B35 front panel

This panel drives the real ESP32-S3 application in esp-emu. It feeds the knob GPIOs and button ADC and displays the simulated ST7789 pixels. The controls and LCD work without a radio or a real LMS server. Simulation runs slower than hardware.

![Playback](../../docs/guide/b35/playback.png) ![Settings](../../docs/guide/b35/settings.png)

## Build once, then test the same application

1. Build the [B35 player](../../recovery/B35.md) and keep its `firmware.bin` and `partitions.bin` together.
2. On x86-64 Linux or WSL2, follow [the lab setup](../../../AGENTS.md) for esp-emu 1.4.0, matching cosim_tcp tools, a Python virtual environment with NumPy, user namespaces and TAP. Use only its tool installation steps. The layout B seed comes from the radio artwork fixture below. Install Tk and enable a graphical session for the window. Automated checks also work without a display.
3. From `edition/` set the paths below. The web directory contains the standard `bootloader.bin` and `boot_app0.bin`. For a Windows build in `F:/mb35` use `/mnt/f/mb35/build-b/muse_radio_squeezelite` under WSL. Choose a new output directory per run.

~~~bash
lab="$HOME/muse-lab"
py="$lab/venv/bin/python"
build="/mnt/f/mb35/build-b/muse_radio_squeezelite"
web="/path/to/webloader/SerialConfig/firmware/s3"
work=$(mktemp -d)
"$py" tools/bench-muse-radio-art.py --seed "$work/stations"
mklittlefs -b 4096 -p 256 -s 917504 -c "$work/stations" "$work/seed.bin"
args=(--lab "$lab" --build "$build" --web "$web" --seed "$work/seed.bin")
"$py" firmware.py simulate "${args[@]}" --output "$work/lcd" --smoke
"$py" firmware.py simulate "${args[@]}" --output "$work/panel"
~~~

The first run opens Settings, selects Connections and exits. Check the PASS line, `boot.log` and four 320 × 240 images in `$work/lcd`. The second opens the interactive panel and writes `screen.png`, `panel.log` and `boot.log` under `$work/panel`. Start these commands directly from Linux. They launch the isolated network namespace themselves.

The GUI uses a test library by default. To try your own LMS, append `--lms 192.168.1.10:9000` to the second command with your server address. The panel relays only TCP 3483 and 9000. The virtual player can then affect real LMS playback.

## Controls

**Click Settings just below the LCD or press F2 once.** The panel holds CHECK for five seconds of emulated time, which can take longer on your computer. It retries once if the sleeping display consumed the first press. Wait for the menu, then use Up/Down, Enter, 3 to go back and 1 to exit. To open the menu at startup, add `--settings` to the interactive command.

- **Mouse:** scroll over a knob, or click its arrows, to turn it. Press and
  hold the knobs and buttons as on the radio (hold VOL for audio diagnostics,
  hold CHECK for five seconds for the settings menu).
- **Keyboard:** Up/Down turn the lower knob, Enter presses it; `+`/`-` turn the
  volume knob, `m` presses it; `1` `2` `3` are the buttons, `c` is CHECK.


The first press after the screen turns off wakes it. A five-second hold on CHECK opens Settings. Turn the station knob to move and press to select. Press 1 to exit, 2 to select or 3 to go back.

## More checks

Reuse the simulated image while the panel is closed. Run from `edition/`.

~~~bash
export MUSE_B_IMAGE="$work/lcd/lab.bin"
unshare -Urn "$py" tools/bench-muse-browser.py --lab "$lab" --output-dir "$work/browser"
unshare -Urn "$py" tools/bench-muse-edition.py --lab "$lab" --codec flac --depth 24 --rate 96000 --seconds 6
~~~

The workflow checks the layout, boot files, application digest and synthetic seed before booting. The 8 MiB test image contains Lab FM at `0x210000` and the B35 application at `0x300000`. It omits the Recovery payload. Never flash this image to a device or use a personal dump as the seed. Use a separate recovery lab to test OTA, power cuts and rollback.
