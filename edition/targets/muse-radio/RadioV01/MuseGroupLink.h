#pragma once
#include <stdint.h>

// Called from the Sendspin player task. No player pointer crosses tasks.
// The session name is public; the six digits stay on the display.
namespace MuseGroupLink {
void ready(const char* clientId);
void code(const char* digits);
bool watching();
bool tick(const char* name, bool playing);
bool takeCancel();
}
