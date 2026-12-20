#pragma once
#include "SettingsMenu.h"
#include <time.h>

// Only the initial trigger uses civil time. All intervals are monotonic,
// including a snooze that spans a clock adjustment or a millis rollover.
struct MuseAlarm {
  enum State { Idle, Connecting, Playing, Chime, Snoozed };
  enum Command { None, Stop, Nap };
  State state=Idle;
  int firedDay=-1, firedMinute=-1;
  uint32_t started=0, deadline=0, lastSound=0;
  bool ringing() const { return state!=Idle && state!=Snoozed; }
  static const char* label(State s) {
    static const char* const names[]={"Idle","Connecting","Radio","Chime","Snoozed"};
    return names[s];
  }
  static bool due(const SettingsValues& v,const tm& t) {
    const bool weekend=t.tm_wday==0 || t.tm_wday==6;
    return t.tm_year>=124 && v.hour==t.tm_hour && v.minute==t.tm_min &&
           (v.days==0 || (v.days==2)==weekend);
  }
  int level(const SettingsValues& v,uint32_t now) const {
    static constexpr int seconds[]={0,10,30,60,120};
    const uint32_t ramp=seconds[v.ramp]*1000;
    if (!ringing()) return -1;
    return ramp && now-started<ramp ? 1+int(v.target*(now-started)/ramp) : v.target+1;
  }
  void tick(const SettingsValues& v,const tm& t,uint32_t now,bool available,bool fresh,Command cmd) {
    if (!v.alarmOn || cmd==Stop) { state=Idle; return; }
    if (ringing()) {
      if (cmd==Nap) {
        static constexpr int minutes[]={5,9,10,15};
        deadline=now+minutes[v.snooze]*60000;
        state=Snoozed;
      } else if (now-started>=1800000) state=Idle;
      else if (state!=Chime) {
        if (fresh) { lastSound=now; state=Playing; }
        if (!available || now-lastSound>=(state==Playing?3000u:8000u)) state=Chime;
      }
      return;
    }
    const int day=t.tm_year*400+t.tm_yday;
    if (state==Snoozed) {
      if (int32_t(now-deadline)<0) return;
    } else if (!due(v,t) || (day==firedDay && firedMinute==v.hour*60+v.minute)) return;
    firedDay=day;
    firedMinute=v.hour*60+v.minute;
    started=lastSound=now;
    state=v.preset && available ? Connecting : Chime;
  }
};
