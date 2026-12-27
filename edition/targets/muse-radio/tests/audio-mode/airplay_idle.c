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
#ifdef MNCAST_BT
    // A sender still delivering packets does not prove that the local
    // clock/decoder produces PCM. Silence encoded as audio does count.
    for (unsigned n=0; n<15; ++n)
        assert(!airplay_expired(&s, 1000000000LL+n*1000000, 4, false, 120*n, 0));
    assert(airplay_expired(&s, 1015000000LL, 4, false, 1800, 0));
    assert(!airplay_expired(&s, 1016000000LL, 4, true, 1800, 0));
    assert(!airplay_expired(&s, 1516000000LL, 4, true, 1800, 0));
    for (unsigned n=0; n<30; ++n)
        assert(!airplay_expired(&s, 1517000000LL+n*1000000, 4, false, 1800, n+1));
    for (unsigned n=1; n<15; ++n)
        assert(!airplay_expired(&s, 1546000000LL+n*1000000, 4, false, 1800+n, 30));
    assert(airplay_expired(&s, 1561000000LL, 4, false, 1815, 30));
#endif
    puts("PASS startup, buffered playout, no progress, pause/resume, new lease, recovery");
}
