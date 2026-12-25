#!/bin/bash
set -eu
ui=$(cd "$(dirname "$0")";pwd)
m="$ui/../../targets/muse-radio"
em++ -Os -std=c++17 -fno-exceptions -fno-rtti -DLV_CONF_INCLUDE_SIMPLE -DLV_LVGL_H_INCLUDE_SIMPLE \
  -I"$ui" -Ilvgl -Ilvgl/include -I"$m/RadioV01" -I"$ui/../lms-view-sim" -I"$m/libraries/TFT_eSPI/Fonts" \
  "$ui/main.cpp" $(find wasm/CMakeFiles/muse.dir -name "*.o") wasm/liblvgl.a \
  --no-entry -sENVIRONMENT=web -sMODULARIZE=1 -sEXPORT_NAME=MuseDisplay -sSINGLE_FILE=1 \
  -sEXPORTED_FUNCTIONS=_init_demo,_show,_key,_paint,_metric,_page,_artbuffer \
  -sEXPORTED_RUNTIME_METHODS=HEAPU16 -sSTACK_SIZE=524288 -sINITIAL_MEMORY=4194304 -o muse.js
wc -c muse.js
