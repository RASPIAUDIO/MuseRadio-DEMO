#!/bin/bash
set -eu
cd "$(dirname "$0")"
tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
mkdir "$tmp/freertos"
printf '#include <stdint.h>\nuint32_t millis();\n' > "$tmp/Arduino.h"
cat > "$tmp/freertos/FreeRTOS.h" <<'STUB'
#include <mutex>
#define portMUX_TYPE std::mutex
#define portMUX_INITIALIZER_UNLOCKED {}
#define portENTER_CRITICAL(p) (p)->lock()
#define portEXIT_CRITICAL(p) (p)->unlock()
STUB
radio=../../targets/muse-radio/RadioV01
c++ -std=c++20 -Wall -Wextra -Werror -fsanitize=address,undefined -no-pie -pthread \
 -DMNCAST_BT=1 -DENABLE_MUSE_LMS=1 -I"$tmp" -I"$radio" \
 test_mncast_bt.cpp "$radio/AudioModeController.cpp" -o "$tmp/session"
"$tmp/session"
printf '#define MUSE_WROVER_LUXE 1\n#define MUSE_WROVER_MNCAST 0\n#define MUSE_WROVER_PROTO 0\n' > "$tmp/MuseWroverProfile.h"
c++ -std=c++20 -Wall -Wextra -Werror -DLUXE_BT=1 -DLUXE_VOICE=1 -I"$tmp" test_luxe_pair.cpp -o "$tmp/luxe"
"$tmp/luxe"
