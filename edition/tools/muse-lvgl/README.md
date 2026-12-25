# Muse Radio display lab

This is an isolated, offline LVGL prototype for the B61 front panel. Open `Muse-LVGL.html` in a desktop browser. It contains the renderer, fonts, album examples, licences and reference captures. Nothing connects to a device, sends audio, installs firmware, or persists settings.

The French host panel surrounds the English radio display. Turn a dial with the mouse wheel. Click the lower dial to select or the upper dial to mute. Hold CHECK for 1.2 seconds to open Settings. Arrow keys move, Enter selects, Escape goes back, and S opens Settings. During manual Wi-Fi entry use only sample text. Holding the upper dial reveals that text. Try the Equalizer tile and click, turn and click to edit a band.

## Scope

- 84 scene shortcuts including player states, setup, network messages, the button guide, configuration, local groups, voice, timers, update states and alerts. Some shortcuts open different positions in the same underlying menu.
- `machine.h` drives the existing SettingsMenu, calibration panel, Multiroom model, button tour and manual Wi-Fi input. Inputs, service events, presets, power state, update progress, time, identities and audio levels are samples. The library and playback screens illustrate the design with offline data. The preview does not exercise all service-specific errors, all translations or Recovery.
- `views.h`, `panels.inc` and `display.h` draw directly through LVGL. `main.cpp` drives the 320 × 240 RGB565 display. The HTML shell handles the dials and copies the resulting pixels to a canvas. It supplies the existing Palm FM and Night Ferry artwork from the guide.
- Compare pairs 24 B61 fast panel captures and 14 older reference images from the documentation with the proposed layout. Labels separate the sources. The fast panel also uses an existing status bar and example data. Screens are references, not synchronized live views.
- UI states do not establish service availability. In particular a preview of the Spotify source does not verify playback.

## Reproduce outside the firmware tree

Start in `edition/` on Linux or WSL with Git, CMake, GCC, Node, Chrome, Emscripten 4.0.15 on PATH, and a Python environment that can run the existing B61 fast emulator. Install the same Pillow, Tk and emulator dependencies as `tools/emulator/fast_panel.py`. Use a fresh build directory.

```bash
ui="$PWD/tools/muse-lvgl"
mkdir -p "$HOME/muse-display-build"
cd "$HOME/muse-display-build"
git clone --branch v9.6.1 --depth 1 https://github.com/lvgl/lvgl.git lvgl
git -C lvgl rev-parse HEAD  # a57f5f6880774798fed780267f0c7f7ed28e4973
npm install --no-save lv_font_conv@1.5.3 playwright-core
bash "$ui/fonts.sh"
emcmake cmake -S "$ui" -B wasm -DROOT="$PWD"
cmake --build wasm -j8
bash "$ui/link.sh"
python3 -B "$ui/references.py" tft
node "$ui/pack.cjs" Muse-LVGL.html tft
export PW_CORE="$PWD/node_modules/playwright-core"
node "$ui/check.cjs" Muse-LVGL.html
node "$ui/gallery.cjs" Muse-LVGL.html
```

`references.py` renders the original fast panel without opening a desktop window. The optional gallery exports the comparison and nine sample screens. Re-run the LVGL library build after changing fonts or `lv_conf.h`. Changes to the C++ views require relinking. Changes to the host shell only require repacking. Use `check.cjs` after each change.

## Measurements and porting limits

Chrome exercised the 84 shortcuts and decoded all 38 comparison images offline. Checks cover settings, tour exit, Wi-Fi validation and reveal, OTA preview and dismissal, simulated grouping, EQ, partial updates, 240 additional scene changes and horizontal overflow at 320, 390, 820 and 1280 CSS pixels. This is a visual and interaction test, not a radio endurance test.

| Resource | Observation |
| --- | --- |
| Partial draw buffer | 320 × 24 × 2 = 15,360 bytes |
| LVGL allocator | 16 KiB reserved, 5,256 bytes peak reported in the tested WASM paths |
| Player animation | 10,868 pixels refreshed at 10 Hz, 14.15% of the screen |
| B61 application | 5,137,280 bytes in a 5,242,880-byte slot, 105,600 bytes free |
| Isolated Xtensa estimate | Approx. 182 KiB for code, read-only data and initialised data |

The Xtensa estimate used the ESP32-S3 GCC 14.2 toolchain, `-Os`, function/data sections and a relocatable link with garbage collection rooted at `init_demo`, `show`, `paint` and `key`. It includes the host harness, demonstration states and shared menu code. It excludes the cost of the real display driver and is **not the firmware size delta**. A full linked image is necessary to decide whether the port fits.

Before deployment, replace the browser-only RGB565 screen mirror and two sample artwork buffers with an SPI flush callback and the existing decoded cover. Reuse existing menu snapshots, render only on the display task, put large non-DMA allocations in PSRAM, and remove redundant fonts and old render paths from the candidate build. Preserve the existing emergency UI until a hardware test establishes actual internal heap, largest block, wake word performance and buffer underruns during concurrent audio, artwork and UI activity. Do not flash this browser prototype.