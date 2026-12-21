#pragma once
#include <stdint.h>

namespace MuseGestures {
constexpr uint32_t settingsMs=1200, favoriteMs=2000, micMs=3000;
enum class Volume { Mute, Info, Mic, Cancel };
inline Volume volume(uint32_t held,bool configured) {
  if (held<600) return Volume::Mute;
  if (configured) return held>=micMs ? Volume::Mic : Volume::Cancel;
  return held>=settingsMs ? Volume::Info : Volume::Cancel;
}
enum class Hint { None, Settings, Save1, Save2, Save3, Info, MicOn, MicOff, Release };
inline Hint hint(bool check,uint32_t held,int favorite,bool vol,uint32_t duration,bool configured,bool armed) {
  if (check && held>=350) return Hint::Settings;
  if (favorite>=0 && favorite<3 && held>=600)
    return held>=favoriteMs ? Hint::Release : Hint(int(Hint::Save1)+favorite);
  if (vol && duration>=600) {
    if (duration>=(configured?micMs:settingsMs)) return Hint::Release;
    if (!configured) return Hint::Info;
    return armed ? Hint::MicOff : Hint::MicOn;
  }
  return Hint::None;
}
inline const char* text(Hint h) {
  switch(h) {
    case Hint::Settings: return "Hold for Settings";
    case Hint::Save1: return "Hold to save preset 1";
    case Hint::Save2: return "Hold to save preset 2";
    case Hint::Save3: return "Hold to save preset 3";
    case Hint::Info: return "Hold for audio info";
    case Hint::MicOn: return "Hold to turn wake mic on";
    case Hint::MicOff: return "Hold to turn wake mic off";
    case Hint::Release: return "Release to confirm";
    default: return "";
  }
}
}
