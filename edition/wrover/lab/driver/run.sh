#!/bin/sh
set -eu
cd "$(dirname "$0")"
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/soc"
touch "$tmp"/Arduino.h "$tmp"/Wire.h "$tmp"/esp32-hal-rmt.h "$tmp"/soc/gpio_struct.h "$tmp"/MuseWroverProfile.h
for profile in luxe luxe8 luxe_unknown mncast proto; do
  luxe=0 mncast=0 proto=0 size=4194304
  case "$profile" in
    luxe) luxe=1 ;;
    luxe8) luxe=1 size=8388608 ;;
    luxe_unknown) luxe=1 size=0 ;;
    mncast) mncast=1 ;;
    proto) proto=1 ;;
  esac
  c++ -std=c++20 -Wall -Wextra -Werror -Wno-unused-parameter -fno-omit-frame-pointer \
      -fsanitize=address,undefined -no-pie -DMUSE_WROVER_LUXE=$luxe -DLUXE_TEST_FLASH_BYTES=$size \
      -DMUSE_WROVER_MNCAST=$mncast -DMUSE_WROVER_PROTO=$proto \
      -I"$tmp" -I../../board -I../../../targets/muse-radio/RadioV01 host.cpp -o "$tmp/test"
  "$tmp/test"
done
c++ -std=c++20 -Wall -Wextra -Werror -fno-omit-frame-pointer \
    -fsanitize=address,undefined -no-pie -DMUSE_WROVER_LUXE=0 -DMUSE_WROVER_MNCAST=1 -DMUSE_WROVER_PROTO=0 \
    -I"$tmp" -I. -I../../board -I../../app spdif.cpp -o "$tmp/spdif"
"$tmp/spdif"
