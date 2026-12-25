#!/bin/bash
set -eu
cd "$(dirname "$0")/../.."
d=$(mktemp -d)
trap 'rm -rf "$d"' EXIT
src=targets/muse-radio/RadioV01
g++ -std=c++17 -I"$src" -Irecovery/ota -Itools/lms-view-sim -I"$src/../libraries/TFT_eSPI/Fonts" \
    recovery/lab/button_guide_test.cpp "$src/SettingsMenu.cpp" "$src/UiTheme.cpp" -o "$d/guide"
"$d/guide"
python3 recovery/lab/ota_confirmation_test.py
