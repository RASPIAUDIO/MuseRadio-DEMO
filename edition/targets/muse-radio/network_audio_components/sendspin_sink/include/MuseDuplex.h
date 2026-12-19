// Muse Radio local consent for a Sendspin live input. No persisted capture state.
#pragma once
#include <atomic>
#include <cstddef>
#include <cstdint>

namespace MuseDuplex {
enum class Mode : uint8_t { Off, Menu, Usb, Mic };

struct Controls {
    std::atomic<Mode> mode{Mode::Off};
    std::atomic<bool> paired{false}, streaming{false};
    std::atomic<uint32_t> frames{0}, dropped{0}, lastWrite{0}, started{0};
    std::atomic<uint32_t> generation{0}, usbPacketMs{0};
    bool hasSignal(uint32_t now) const {
        if (!armed()) return false;
        const auto packet=usbPacketMs.load();
        return mode==Mode::Mic || (mode==Mode::Usb && packet && now-packet<250);
    }
    bool armed() const {
        const auto m=mode.load();
        return paired && (m==Mode::Mic || m==Mode::Usb);
    }
    void stop() {
        mode=Mode::Off;
        streaming=false;
        ++generation;
    }
    void link(bool connected) {
        paired=connected;
        if (!connected && mode!=Mode::Off) stop();
    }
    // Only the local, debounced CHECK release may enter the menu. A key
    // already pressed when the menu appears must never authorize the mic.
    bool menu(uint32_t now) {
        if (!paired || mode!=Mode::Off) return false;
        started=now;
        mode=Mode::Menu;
        return true;
    }
    bool select(unsigned button, uint32_t now) {
        if (mode!=Mode::Menu) return false;
        const uint32_t elapsed=now-started.load();
        if (elapsed<350) return true;
        if (button>1 || !paired || elapsed>=12000) {stop(); return true;}
        frames=0; dropped=0; lastWrite=0; started=now;
        ++generation;
        Mode expected=Mode::Menu;
        mode.compare_exchange_strong(expected,button ? Mode::Mic : Mode::Usb);
        return true;
    }
    void service(uint32_t now) {
        const auto m=mode.load();
        if (m==Mode::Off) return;
        const int32_t age=int32_t(now-started.load());
        if (!paired || (m==Mode::Menu ? age>=12000 :
              (frames.load() ? int32_t(now-lastWrite.load())>=4000 : age>=90000))) stop();
    }
    bool accepts(Mode m) const {
        return streaming && paired && mode==m && (m==Mode::Mic || m==Mode::Usb);
    }
    const char* input() const {
        switch(mode.load()){
            case Mode::Usb:return "usb";
            case Mode::Mic:return "microphone";
            case Mode::Menu:return "select";
            default:return "off";
        }
    }
};
inline Controls control;
void push(Mode input, const uint8_t *pcm, size_t bytes, uint32_t ticket);
} // namespace MuseDuplex
