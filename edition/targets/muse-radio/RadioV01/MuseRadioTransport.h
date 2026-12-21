#pragma once
#include <atomic>
#include <stdint.h>

// An explicit stop is independent of mute, saved volume and receiver ownership.
// Only loop() changes the selection. Only playRadio() closes/reopens the stream.
namespace MuseRadioTransport {
enum class Request : uint8_t { None, Stop, Resume, Toggle };
struct State {
  std::atomic<Request> pending{Request::None};
  std::atomic<bool> stopped{false};
  void request(Request what) { pending.store(what); }
  bool service(bool standalone) {
    auto cmd=pending.exchange(Request::None);
    if (!standalone || cmd==Request::None) return false;
    bool next=cmd==Request::Toggle ? !stopped.load() : cmd==Request::Stop;
    return stopped.exchange(next)!=next;
  }
  void tune() { stopped.store(false); }
};
extern State state;
}
