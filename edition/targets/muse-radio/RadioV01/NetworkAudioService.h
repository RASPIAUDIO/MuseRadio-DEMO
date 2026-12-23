#pragma once

#include <cstddef>
#include <cstdint>
#include "AudioModeController.h"

class Audio;

struct NetworkAudioHooks {
  void (*begin)(AudioMode source);
  void (*end)(AudioMode source);
  void (*volume)(AudioMode source, uint8_t percent, bool muted, bool fallback);
  void (*metadata)(AudioMode source, const char* title, const char* artist, const char* station);
  void* (*decodeArtwork)(const uint8_t* jpeg, size_t length);
  void (*showArtwork)(AudioMode source, const void* image);
};

struct NetworkAudioDiagnostics {
  const char* codec;
  const char* sync;
  const char* counter;
  uint32_t events;
};

struct NetworkAudioProgress {
  bool known;
  uint32_t positionMs;
};

void networkAudioBegin(Audio& audio, const char* airplayName, const NetworkAudioHooks& hooks);
// Consume one short USB block under the same output lock as the receivers.
// Dropped blocks during handover count as consumed, not as I2S underruns.
size_t networkAudioWriteUsbPCM(Audio& audio, const uint8_t* data, size_t bytes, uint32_t rate, uint8_t channels);
bool networkAudioAirPlay2Running();
bool networkAudioAirPlay2Enabled();
void networkAudioFlushSettings();
void networkAudioCancelPlayback(AudioMode source);
void networkAudioDiagnostics(AudioMode source, NetworkAudioDiagnostics& diagnostics);
NetworkAudioProgress networkAudioSendspinProgress();
#if ENABLE_MUSE_LMS
void networkAudioRadioLink(bool active);
NetworkAudioProgress networkAudioAirProgress();
bool networkAudioLmsLive();
uint32_t networkAudioLmsDurationMs();   // length of the LMS track, 0 if unknown
uint32_t networkAudioLmsPositionMs();    // where the LMS track is, seeks included
void networkAudioLmsHold(uint32_t ms);   // LMS plays silence for this long
void networkAudioLmsResuming(bool resuming);   // a seek follows: position not known yet
bool networkAudioLmsPositionPending();   // true until it is
#endif
char* networkAudioSendspinToken();
bool networkAudioSetEnabled(AudioMode source, bool enabled);
