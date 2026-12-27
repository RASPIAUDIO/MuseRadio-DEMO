// Host-only regression test for the MnCast metadata / OTA arbitration.
#include "../portal/MnHttps.h"
#include <cassert>
#include <cstdio>
#include <thread>

int main() {
    using namespace MnHttps;
    Gate gate;
    Request req;
    assert(req.poll(gate, 0) == Pending::Idle);
    for (uint32_t i=0; i<500; ++i) {
        const uint32_t t=UINT32_MAX - i*23;
        assert(gate.claim()); // metadata already running when Check GitHub is clicked
        req.queue(t);
        assert(req.poll(gate,t+1) == Pending::Wait);
        assert(req.poll(gate,t+500) == Pending::Wait);
        std::thread done([&] { gate.release(); });
        done.join();
        assert(req.poll(gate,t+501) == Pending::Start);
        assert(req.poll(gate,t+502) == Pending::Idle);
        assert(!gate.claim()); // no track fetch during TLS or signature verification
        gate.release();
        req.queue(t);
        assert(req.poll(gate,t) == Pending::Start);
        gate.release(); // e.g. task creation failure
        assert(gate.claim());
        req.queue(t);
        assert(req.poll(gate,t+14999) == Pending::Wait);
        assert(req.poll(gate,t+15000) == Pending::TimedOut);
        assert(req.poll(gate,t+15001) == Pending::Idle);
        assert(!gate.claim()); // timeout never steals another task's lock
        gate.release();
    }
    puts("PASS 500 cycles: in-flight metadata, OTA exclusion, failure, timeout, millis rollover");
}
