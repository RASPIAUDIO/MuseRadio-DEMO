#pragma once
#include <cstddef>
#include <cstdint>

namespace MuseHA {
// Physical dial edges only. The network cannot open the microphone.
void begin();
bool enabled();
bool connected();
bool active();
bool capturing();
bool stationHold(unsigned index, uint32_t duration);
void voiceDown();
void voiceUp();
void cancel();
void microphone(const uint8_t* stereo, size_t bytes);
bool render(uint32_t rate, int32_t* stereo, size_t frames, bool idle=false);
bool needsClock();
bool banner(char* line, size_t size, bool& listening);
void settings(); // USB loopback only
}
