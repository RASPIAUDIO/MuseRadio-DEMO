#pragma once
#include <TFT_eSPI.h>
#include <initializer_list>

// The lower dial is the target at both steps. Pulse the arrow only, leaving
// the radio artwork, offer timer and button handlers untouched.
namespace MuseHint {
constexpr uint16_t blue=0x05FE, orange=0xFD20;
inline void pointer(TFT_eSPI& lcd, bool review, bool lit) {
  const int c=lit?TFT_BLACK:(review?orange:blue);
  lcd.fillRect(292,233,6,2,c);
  for(int n=0;n<4;n++) lcd.fillRect(298+n,230+n,1,8-2*n,c);
}
inline void banner(TFT_eSPI& lcd, bool review, unsigned version, unsigned seconds) {
  const int bg=review?orange:blue;
  lcd.fillRect(0,218,320,22,bg);
  lcd.setTextDatum(TL_DATUM);
  lcd.setTextColor(TFT_BLACK,bg);
  char text[64];
  if(review) snprintf(text,sizeof text,"B%u   Lower: install   Upper: later  %us",version,seconds);
  else snprintf(text,sizeof text,"B%u   Lower: review   Upper: later",version);
  if(lcd.textWidth(text,2)>281) {
    if(review) snprintf(text,sizeof text,"B%u  Lower: install  Upper: later %us",version,seconds);
    else snprintf(text,sizeof text,"B%u  Lower: review   Upper: later",version);
  }
  lcd.drawString(text,6,221,2);
  // Two stacked knobs in the same position as on the front panel.
  for(int y : {223,234}) {
    lcd.fillRect(305,y-3,9,7,TFT_BLACK);
    lcd.fillRect(306,y-4,7,9,TFT_BLACK);
  }
  lcd.fillRect(307,221,5,5,bg);
  pointer(lcd,review,true);
}
} // namespace MuseHint
