#pragma once
#include <atomic>
#include <stdint.h>

namespace MnHttps {
// Only metadata and update checks compete for this slot. The audio path
// never takes this lock. The checking phase defers new metadata lookups.
class Gate {
    std::atomic_flag active = ATOMIC_FLAG_INIT;
public:
    bool claim() { return !active.test_and_set(std::memory_order_acquire); }
    void release() { active.clear(std::memory_order_release); }
};

enum class Pending { Idle, Wait, Start, TimedOut };

// Only the portal loop owns Request. Unsigned subtraction tolerates millis rollover.
class Request {
    uint32_t since = 0;
    bool queued = false;
public:
    void queue(uint32_t now) { since=now; queued=true; }
    Pending poll(Gate& gate,uint32_t now) {
        if(!queued) return Pending::Idle;
        if(now-since>=15000) {
            queued=false;
            return Pending::TimedOut;
        }
        if(!gate.claim()) return Pending::Wait;
        queued=false;
        return Pending::Start;
    }
};
}
