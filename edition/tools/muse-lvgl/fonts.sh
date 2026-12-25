#!/usr/bin/env bash
set -eu
mkdir -p fonts
md=lvgl/scripts/generators/built_in_font/Montserrat-Medium.ttf
bd=lvgl/tests/src/test_files/fonts/Montserrat-Bold.ttf
for size in 12 15 18 22 32 54; do
  f=$md
  range='0x20-0x7e,0xA0-0xFF,0x152,0x153,0x2019,0x2026'
  [ "$size" -lt 18 ] || f=$bd
  [ "$size" -lt 32 ] || range='0x20,0x25,0x2d-0x3a'
  node_modules/.bin/lv_font_conv --no-compress --no-kerning --size "$size" --font "$f" --bpp 2 -r "$range" --format lvgl -o "fonts/muse$size.c"
done
