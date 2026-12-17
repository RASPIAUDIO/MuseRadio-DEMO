#pragma once

using MuseSaveWifi = bool (*)(const char* ssid, const char* password);

void museImprovBegin(MuseSaveWifi saveCredentials, const char* version);
void museImprovService();
bool museImprovQuiet();
