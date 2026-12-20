#pragma once
#include <cmath>

// 136 x 52, left of the cover. Relative stereo RMS, not calibrated dBu.
template<class Canvas>
void drawTwinVu(Canvas& panel,const float (&level)[2]) {
  constexpr unsigned ink=0x2943, red=0xC146, cream=0xFF14;
  panel.fillSprite(0);
  panel.setTextDatum(MC_DATUM);
  for(int side=0;side<2;side++) {
    const int x=34+68*side;
    panel.fillRect(x-33,1,66,50,0x8B47);
    panel.fillRect(x-32,2,64,48,cream);
    panel.fillRect(x-32,2,64,2,0xEE09);
    panel.setTextColor(ink,cream);
    panel.drawString(side?"R":"L",x-25,40,1);
    panel.drawString("VU",x,26,1);
    int lastX=0,lastY=0;
    for(int tick=0;tick<=20;tick++) {
      const float angle=-0.80f+0.08f*tick;
      const float dx=sinf(angle),dy=-cosf(angle);
      const int xx=x+lroundf(36*dx), yy=44+lroundf(36*dy);
      const unsigned color=tick>=16?red:ink;
      if (tick) panel.drawLine(lastX,lastY,xx,yy,color);
      const int inner=tick%5==0?30:33;
      panel.drawLine(xx,yy,x+lroundf(inner*dx),44+lroundf(inner*dy),color);
      lastX=xx; lastY=yy;
    }
    const float theta=-0.80f+level[side]*1.60f;
    panel.drawLine(x,44,x+lroundf(38*sinf(theta)),44-lroundf(38*cosf(theta)),red);
    panel.fillRect(x-3,42,7,5,ink);
  }
}
