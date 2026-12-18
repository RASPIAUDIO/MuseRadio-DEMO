#!/usr/bin/env bash
# Run only in a clean, disposable folder with synthetic input.
set -euo pipefail
src="$(cd "$(dirname "$0")" && pwd)"
: "${WEB:?Directory with original release images}"
: "${BUILD:?Directory containing B firmware.bin and partitions.bin}"
: "${SEED:?Synthetic LittleFS (see README)}"
: "${EMU:?Path to esp-emu 1.4.0}"
: "${ROM_PYTHON:?Linux interpreter with esptool installed}"
: "${FIXTURE:?Emulator player build}"
: "${RELEASE:?Signed release assets}"
# Only the OTA scenario uses the new candidate. Wired migration needs
# exactly the baseline image pinned into the existing Recovery build.
baseline="${BASELINE:-$BUILD}"
for mode in old rom cuts players upload button github; do
    player="$baseline"
    if [[ "$mode" == github ]]; then player="$BUILD"; fi
    echo "$mode"
    if [[ "$mode" == rom ]]; then
        unshare -Urn bash -c 'ip link set lo up; exec "$@"' _ "$ROM_PYTHON" -u "$src/rom.py" "$EMU" "$WEB"
        unshare -Urn bash -c 'ip link set lo up; exec "$@"' _ "$ROM_PYTHON" -u "$src/rom.py" "$EMU" "$WEB" --torn
    else
        unshare -Urn python3 -u "$src/sim.py" "$WEB" "$player" "$SEED" "$EMU" "$mode" "$FIXTURE" "$RELEASE"
    fi
done
