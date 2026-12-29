#pragma once
#include "MnUpdate.h"
#include "Screen.h"

namespace Board::Screen {
// A notice replaces only the source line. The title, artist and spectrum
// remain live. Review and installation use the full 128 x 64 display.
inline void updateRow(uint8_t* out,int page,uint32_t card) {
  const auto state=MnUpdate::view(card);
  char line[22];
  memset(out,0,128);
  if(state==MnUpdate::Notice) {
    snprintf(line,sizeof line,"B%u CLICK TO VIEW",unsigned(MnUpdate::version(card)));
    text(out,1,line);
    for(int i=0;i<128;i++) out[i]^=0xff;
    return;
  }
  if(page==0) {
    const char* heading=state==MnUpdate::Review?"INSTALL UPDATE?":
                        state==MnUpdate::Installing?"UPDATING":
                        state==MnUpdate::Installed?"UPDATE COMPLETE":"UPDATE STOPPED";
    text(out,64-3*strlen(heading),heading);
  } else if(page==1) memset(out,8,128);
  else if(page==2 || page==3) {
    snprintf(line,sizeof line,"B%u",unsigned(MnUpdate::version(card)));
    text(out,64-6*strlen(line),line,page-2);
  } else if(page==5 || page==7) {
    const char* msg=state==MnUpdate::Review?(page==5?"CLICK TO INSTALL":"TURN FOR LATER"):
                    state==MnUpdate::Installing?(page==5?"KEEP POWER ON":"AUTO RESTART"):
                    state==MnUpdate::Installed?"READY":"CHECK SETTINGS";
    if(page==5 || state==MnUpdate::Review || state==MnUpdate::Installing)
      text(out,64-3*strlen(msg),msg);
  }
}
}
