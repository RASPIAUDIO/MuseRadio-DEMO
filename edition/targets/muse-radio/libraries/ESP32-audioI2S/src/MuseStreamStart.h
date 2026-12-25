#pragma once
#include <stdint.h>

namespace MuseStreamStart {
// Wait only at the start of a live AAC/MP3 connection. Fast servers often
// deliver their initial burst a few packets after the first complete frame.
// The original decoder threshold still applies before this additional gate.
inline bool ready(uint32_t now, uint32_t first, unsigned filled, bool live) {
    return !live || filled >= 24u * 1024 || uint32_t(now - first) >= 400;
}

// Keep the first auxiliary TLS handshake out of the decoder startup path.
// A station without PCM timestamps must not permanently lose its metadata.
inline bool mediaReady(uint32_t now, uint32_t opened, uint32_t last, uint32_t& first) {
    if (uint32_t(now - opened) >= 7500) return true;
    if (!last || int32_t(last - opened) <= 0 || int32_t(now - last) > 250) {
        first = 0;
        return false;
    }
    if (!first) first = last;
    return uint32_t(last - first) >= 1800;
}
}
