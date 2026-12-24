# Muse Radio LMS list test

Run from `edition/` in WSL with g++ installed. This uses the portable browser and drawing code from the firmware, Font 2 from TFT_eSPI, and a synthetic artist list. It compares all 320 × 240 pixels on each step. The PPM files contain only the menu area below the status icons. This test covers list navigation, scrolling, text fitting and changes in selection. It does not simulate SPI timing or the physical panel.

```sh
d="$PWD/targets/muse-radio"
r="$d/RadioV01"
t="$PWD/tools/lms-view-sim"
mkdir -p build/bench/lms-view
cd build/bench/lms-view
g++ -std=c++17 -I"$t" -I"$r" -I"$d/libraries/TFT_eSPI/Fonts" -I"$d/libraries/ArduinoJson/src" \
  "$t/check.cpp" "$r/LmsBrowser.cpp" "$r/ListViewDraw.cpp" "$r/SettingsMenu.cpp" "$r/UiTheme.cpp" -o check-screen
./check-screen
```

## German metadata and navigation

In the same shell and working directory, run the text tests against both stock fonts.

~~~sh
g++ -std=c++17 -O1 -fsanitize=address,undefined -fno-sanitize-recover=all -no-pie \
  -I"$t" -I"$r" -I"$d/libraries/TFT_eSPI/Fonts" -I"$d/libraries/ArduinoJson/src" \
  "$t/check-german.cpp" "$r/LmsBrowser.cpp" "$r/ListViewDraw.cpp" \
  "$r/SettingsMenu.cpp" "$r/UiTheme.cpp" -o check-german
./check-german
~~~

Open **german-text.ppm** to inspect the two font sizes and **german-list.ppm** for the LMS Artists list. These use synthetic labels. The test compares precomposed and decomposed umlauts, checks that sharp S has its own shape, and compares a cropped reference against 120 different scroll positions. It also checks malformed and truncated UTF-8. German letters retain their original spelling in the browser model. Other Latin-1 accents still use the existing ASCII approximation.

For the firmware test with GPIO, ADC and a private network, see ../bench-muse-browser.py.
