#pragma once
#include "MuseTour.h"
#include <TFT_eSPI.h>

namespace MuseTour {
struct Card { const char *title, *one, *two, *three; };
constexpr Card cards[] = {
  {"Stations", "Turn the lower dial", "to browse. Press it", "to play a station."},
  {"Volume", "Turn the upper dial", "to adjust sound.", "Press to mute."},
  {"Favourites", "Tap 1, 2 or 3 to play.", "Hold for 2 seconds", "to save a station."},
  {"CHECK", "Tap to switch source.", "Hold until Settings", "opens. Tap to exit."},
  {"Blue update", "Press the lower dial", "once to review.", "Wait for orange."},
  {"Orange update", "Lower dial to install.", "Upper dial for later.", "Keep power on."}
};
static_assert(sizeof(cards)/sizeof(*cards)==Count, "Each step needs a card");

// Use the existing TFT primitives and Font 2. Only the highlighted controls
// change every 300 ms. There is no framebuffer or animated image in flash.
class View {
  TFT_eSPI& lcd;
  static constexpr int night=0x0864, shell=0x2189, metal=0x8493, ink=0xFFFF,
                       light=0xC6DC, mint=0x57B9, blue=0x05FE, orange=0xFD20;
  void box(int x,int y,int w,int h,int c) { lcd.fillRect(x,y,w,h,c); }
  void text(int x,int y,const char* s,int c=ink, int bg=night) {
    lcd.setTextColor(c,bg);
    lcd.drawString(s,x,y,2);
  }
  void disc(int x,int y,int r,int c) {
    int w=r;
    for(int h=0;h<=r;h++) {
      while(w*w+h*h>r*r) --w;
      box(x-w,y+h,w*2+1,1,c);
      if(h) box(x-w,y-h,w*2+1,1,c);
    }
  }
  void control(int x,int y,int r,bool on,int tint) {
    disc(x,y,r+2,on?tint:shell);
    disc(x,y,r,on?night:metal);
    disc(x,y,r-2,on?ink:0x42AD);
  }
  void tick(int c) {
    for(int i=0;i<3;i++) box(80+i,132+i,2,2,c);
    for(int i=0;i<5;i++) box(83+i,134-i,2,2,c);
  }
 public:
  explicit View(TFT_eSPI& t) : lcd(t) {}
  void draw(int step,int phase,bool full) {
    if(step<0 || step>=Count) return;
    const auto& card=cards[step];
    const int accent=step==Review ? blue : step==Install ? orange : mint;
    const int pulse=(phase%4==3)?metal:accent;
    if(full) {
      lcd.setRotation(1);
      lcd.setTextDatum(TL_DATUM);
      box(0,24,320,196,night);
      text(11,30,step>=Review?"Button guide   /   Example":"Button guide",light);
      char pos[14];
      snprintf(pos,sizeof pos,"%d / %d",step+1,int(Count));
      lcd.setTextDatum(TR_DATUM);
      text(308,30,pos,accent);
      lcd.setTextDatum(TL_DATUM);
      for(int i=0;i<Count;i++) box(11+i*50,53,46,3,i<=step?accent:shell);
      lcd.fillRoundRect(10,74,139,89,9,shell);
      for(int j=0;j<10;j++) for(int i=0;i<6;i++) box(17+i*7+(j%2)*2,82+j*8,3,3,night);
      box(59,82,49,39,0);
      for(int i=0;i<8;i++) {
        const int h=4+(i*11)%17;
        box(64+i*5,108-h,3,h,blue);
      }
      box(59,113,49,8,step>=Review?accent:night);
      disc(66,133,4,0); disc(101,133,4,0);
      text(159,69,card.title,accent);
      text(159,97,card.one);
      text(159,118,card.two);
      text(159,139,card.three);
      box(11,175,298,1,shell);
      lcd.setTextDatum(TC_DATUM);
      text(160,188,step==Count-1?"Press lower dial to finish":"Press lower dial for next tip",mint);
      lcd.setTextDatum(TL_DATUM);
    }
    const bool lower=step==Stations || step>=Review;
    if(full || lower) control(128,140,11,lower,pulse);
    if(full || step==Volume || step==Install)
      control(128,97,11,step==Volume || step==Install,step==Install?light:pulse);
    if(full || step==Check) {
      control(83,133,6,step==Check,pulse);
      tick(step==Check?night:ink);
    }
    if(full || step==Presets)
      for(int i=0;i<3;i++) control(66+17*i,151,5,step==Presets && (phase%3)==i,mint);
  }
};
} // namespace MuseTour
