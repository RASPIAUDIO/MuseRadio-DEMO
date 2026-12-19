#include "MuseDuplex.h"
#include <cassert>
#include <cstdio>
using namespace MuseDuplex;
int main() {
    Controls d;
    assert(!d.menu(0) && !d.select(1,1) && !d.armed());
    for (unsigned i=0;i<200;++i) {
        const uint32_t t=i*50000U-1000U;
        d.link(true);
        assert(d.menu(t));
        assert(d.select(1,t+100) && !d.armed());
        assert(d.select(i%2,t+500) && d.armed());
        assert(!d.accepts(Mode::Mic) && !d.accepts(Mode::Usb));
        d.usbPacketMs=t+500;
        assert(d.hasSignal(t+510));
        assert(d.hasSignal(t+750)==bool(i%2));
        d.streaming=true;
        const Mode m=i%2?Mode::Mic:Mode::Usb;
        assert(d.accepts(m));
        assert(!d.accepts(i%2?Mode::Usb:Mode::Mic));
        d.frames=441; d.lastWrite=t+1600;
        d.service(t+1599); assert(d.armed());
        d.service(t+5600); assert(!d.armed());
        assert(!d.accepts(m));
        assert(d.menu(t)); d.service(t+12000);
        assert(!d.select(1,t+12900));
        assert(d.menu(t)); d.select(1,t+450);
        d.link(false); assert(!d.armed() && d.mode==Mode::Off);
        d.link(true); assert(!d.armed());
        d.menu(t); d.select(0,t+500); d.service(t+90500);
        assert(!d.armed());
        d.menu(t); d.select(2,t+500); assert(!d.armed());
    }
    puts("PASS 200 duplex consent, source isolation, disconnect, idle, cancellation and rollover cycles");
}