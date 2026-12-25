#pragma once
#include <stdint.h>

// Called from the Sendspin player task. No player pointer crosses tasks.
// The session name is public; the six digits stay on the display.
namespace MuseGroupLink {
void ready(const char* clientId);
void code(const char* digits);
// Snapshot for an external server. A nearby Muse owns its own pairing view.
bool externalCode(char (&digits)[7]);
bool watching();
bool guest(const char* serverId);
bool tick(const char* name,const char* serverId,bool paired,bool playing);
bool listening();
bool discoverable();
bool invitePlayer(uint32_t ip,uint32_t ticket,const char* playerId,const char* serverId);
bool takeCancel();
}
