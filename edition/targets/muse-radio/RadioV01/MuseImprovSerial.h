#pragma once

using MuseSaveWifi = bool (*)(const char* ssid, const char* password);

void museImprovBegin(MuseSaveWifi saveCredentials, const char* version);
void museImprovService();
bool museImprovQuiet();

// A USB provisioning attempt takes precedence over the local dial.
bool museImprovJoining();
