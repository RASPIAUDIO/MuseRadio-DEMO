#pragma once
#include "MuseRoom.h"

namespace MuseRoom {
struct Report {
  Status state=Status::Idle;
  Trim proposed{};
  uint8_t progress=0;
};
#if ENABLE_MUSE_LMS
void load();
Trim saved();
Trim effective();
bool persist(Trim value);
void preview(Trim value);
void cancel();
bool running();
bool render(uint32_t rate,int32_t* stereo,size_t frames,bool idle=false);
void input(uint32_t rate,const uint8_t* stereo,size_t bytes);
void interrupt(Status reason);
Report start(unsigned rate,int volume);
Report poll(int volume);
#endif
}
