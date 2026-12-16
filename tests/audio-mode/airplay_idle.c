#include "airplay_idle.h"
#include <assert.h>
#include <stdio.h>
int main(void) {
    airplay_idle_t s = {0};
    assert(!airplay_expired(&s, 0, 1, false, 0, 0));
    assert(!airplay_expired(&s, 11999999, 1, false, 0, 0));
    assert(airplay_expired(&s, 12000000, 1, false, 0, 0));
    // Packet delivery can pause during buffered playout. Also covers digital silence.
    for (unsigned n = 0; n < 100; ++n)
        assert(!airplay_expired(&s, 13000000 + n*1000000, 2, false, 500, n));
    assert(!airplay_expired(&s, 116999999, 2, false, 500, 99));
    assert(airplay_expired(&s, 117000000, 2, false, 500, 99));
    assert(!airplay_expired(&s, 118000000, 2, true, 500, 99));
    assert(!airplay_expired(&s, 400000000, 2, true, 500, 99));
    assert(!airplay_expired(&s, 409000000, 2, false, 500, 99));
    assert(!airplay_expired(&s, 440000000, 3, false, 500, 99));
    assert(!airplay_expired(&s, 451000000, 3, false, 510, 99));
    assert(!airplay_expired(&s, 460000000, 3, false, 510, 100));
    assert(!airplay_expired(&s, 464900000, 3, false, 511, 100));
    assert(!airplay_expired(&s, 469000000, 3, false, 511, 100));
    assert(airplay_expired(&s, 469900000, 3, false, 511, 100));
    assert(!airplay_expired(&s, 999000000, 0, false, 0, 0));
    puts("PASS startup, buffered playout, no progress, pause/resume, new lease, recovery");
}
