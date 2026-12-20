#pragma once
#include "MuseWifiView.h"
#include <qrcodeR.h>
#include <cassert>

// Portable TFT subset for the offline panel. Reuse the board's Font 2 bitmaps.
class WifiCanvas {
  int datum=TL_DATUM, size=1, fg=0;
 public:
  int ox=0,oy=0;
  uint16_t screen[240][320]{};
  void setTextSize(int n) { size=n; }
  void setTextDatum(int d) { datum=d; }
  void setTextColor(int ink,int) { fg=ink; }
  void fillRect(int x,int y,int w,int h,int color) {
    x+=ox;y+=oy;
    assert(x>=0 && y>=0 && x+w<=320 && y+h<=240);
    for(int j=y;j<y+h;j++) for(int k=x;k<x+w;k++) screen[j][k]=color;
  }
  void fillCircle(int x,int y,int r,int color) {
    for(int j=-r;j<=r;j++) for(int k=-r;k<=r;k++)
      if(j*j+k*k<=r*r) fillRect(x+k,y+j,1,1,color);
  }
  void drawCircle(int x,int y,int r,int color) {
    fillCircle(x,y,r,color); fillCircle(x,y,r-1,MuseWifi::panel);
  }
  int glyph(unsigned char ch) const {return ch>=32 && ch<=126 ? ch-32 : '?'-32;}
  int textWidth(const char* txt,int) {
    int w=0;
    for(;*txt;txt++) w+=widtbl_f16[glyph(*txt)];
    return w*size;
  }
  void drawString(const char* s,int x,int y,int f) {
    if(datum==TC_DATUM) x-=textWidth(s,f)/2;
    if(datum==TR_DATUM) x-=textWidth(s,f);
    for(;*s;s++) {
      int i=glyph(*s);
      int w=widtbl_f16[i];
      auto bits=chrtbl_f16[i];
      for(int a=0;a<16;a++) for(int b=0;b<w-1;b++)
        if(bits[a*((w+6)/8)+b/8] & (128>>(b%8))) fillRect(x+b*size,y+a*size,size,size,fg);
      x+=w*size;
    }
  }
};

static MuseWifi::Setup wizard;
static bool wifiFromMenu=true;
static void wifiKey(int key,int movement=0) {
  const auto action=wizard.input(key,movement,0);
  using namespace MuseWifi;
  if(action==Action::Scan) {
    wizard.add("Home Wi-Fi",false);
    wizard.add("Garden",false);
    wizard.add("Guest Wi-Fi",true);
    wizard.scanned();
  }
  if(action==Action::Connect) wizard.saved(); // synthetic, never touch host Wi-Fi
}
extern "C" void wifi_reset() { wizard.welcome(); }
extern "C" int wifi_page() { return int(wizard.page); }
extern "C" void wifi_draw(unsigned char* rgb,int phase,bool reveal) {
  static WifiCanvas canvas;
  MuseWifi::View<WifiCanvas> view{canvas};
  canvas.ox=canvas.oy=0;
  if(!wizard.active()) {
    view.start("MuseRadio-DEMO","museradio","",wifiFromMenu);
    QRCode qr;
    uint8_t bits[256];
    assert(qrcode_getBufferSize(4)<=sizeof bits);
    qrcode_initText(&qr,bits,4,0,"WIFI:T:WPA;S:MuseRadio-DEMO;P:museradio;H:false;;");
    for(int y=0;y<qr.size;y++) for(int x=0;x<qr.size;x++)
      if(qrcode_getModule(&qr,x,y)) canvas.fillRect(21+x*3,45+y*3,3,3,0);
  } else view.manual(wizard,reveal);
  if(!wizard.active() || wizard.page==MuseWifi::Page::List) {
    canvas.ox=wizard.active()?253:257;
    canvas.oy=wizard.active()?32:63;
    view.motion(!wizard.active(),phase);
  }
  for(const auto& row:canvas.screen) for(uint16_t c:row) {
    *rgb++=(c>>11)*255/31;
    *rgb++=((c>>5)&63)*255/63;
    *rgb++=(c&31)*255/31;
  }
}
