#pragma once
#include <stddef.h>
#include <stdint.h>
struct cJSON;
namespace MuseGroup {
bool start(const char* ip, const char* token);
bool wakePaused();
void stop();
void status(cJSON* root);
void process(uint8_t source, uint32_t rate, int32_t* pcm, size_t frames, size_t dma);
}
