#!/usr/bin/env bash
# Use the production TCP reader with a real POSIX socket and a simulated RTOS.
set -euo pipefail
cd "$(dirname "$0")"
src=${1:-../../targets/muse-radio/network_audio_components/airplay2/upstream/audio}
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
cp "$src/audio_stream_buffered.c" "$tmp/"
mkdir "$tmp/freertos" "$tmp/network"
touch "$tmp"/{audio_receiver_internal,esp_heap_caps,esp_timer,freertos/idf_additions,esp_log,audio_crypto,network/socket_utils}.h
cc -std=gnu11 -O2 -Wall -Werror -Wno-unused-variable -pthread -DMNCAST_BT=1 \
    -I"$tmp" test_airplay_close.c -o "$tmp/close"
timeout 12 "$tmp/close"
