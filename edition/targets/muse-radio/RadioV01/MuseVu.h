#pragma once
#include <cmath>

// Single 136 x 52 dial beside the cover. Relative RMS, not calibrated dBu.
template<class Canvas>
void drawMonoVu(Canvas& panel,float level) {
  constexpr unsigned ink=0x2943, red=0xC146, cream=0xFF14;
  constexpr int cx=68, pivot=44;
  panel.fillSprite(0);
  panel.fillRect(1,1,134,50,0x8B47);
  panel.fillRect(2,2,132,48,cream);
  panel.fillRect(2,2,132,2,0xEE09);
  panel.setTextDatum(MC_DATUM);
  panel.setTextColor(ink,cream);
  panel.drawString("VU",25,40,1);

  // The wide arc and the needle share the same target at each graduation.
  int lastX=0,lastY=0;
  for(int tick=0;tick<=30;tick++) {
    const float angle=-0.75f+0.05f*tick;
    const float dx=sinf(angle),dy=-cosf(angle);
    const int x=cx+lroundf(82*dx), y=90+lroundf(82*dy);
    const unsigned color=tick>=24?red:ink;
    if (tick) panel.drawLine(lastX,lastY,x,y,color);
    if (tick>=25) panel.drawLine(lastX,lastY+1,x,y+1,red);
    const int inner=tick%5==0?74:78;
    panel.drawLine(x,y,cx+lroundf(inner*dx),90+lroundf(inner*dy),color);
    lastX=x; lastY=y;
  }
  const float theta=-0.75f+level*1.50f;
  panel.drawLine(cx,pivot,cx+lroundf(84*sinf(theta)),90-lroundf(84*cosf(theta)),red);
  panel.fillRect(cx-6,pivot-1,13,5,ink);
  panel.fillRect(cx-4,pivot-3,9,2,ink);
  panel.fillRect(cx-1,pivot,3,2,0xEE09);
}
