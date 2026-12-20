#pragma once
#include "MuseWifiSetup.h"

namespace MuseWifi {
constexpr uint16_t night=0x0864, panel=0x1168, aqua=0x469F, mint=0x572F,
                   white=0xFFFF, dim=0xB639, amber=0xFE4A, blue=0x1276;

// All pages are drawn from the same primitives on the TFT and in the simulator.
// Keep the QR and all instructions static while the dial hints are moving.
template<class Screen> struct View {
  Screen& d;
  void box(int x,int y,int w,int h,int color) { d.fillRect(x,y,w,h,color); }
  void text(int x,int y,const char* s,int fg=white,int bg=night,int datum=TL_DATUM,int scale=1) {
    d.setTextSize(scale);
    d.setTextDatum(datum);
    d.setTextColor(fg,bg);
    d.drawString(s,x,y,2);
    d.setTextSize(1);
  }
  void mid(int x,int y,const char* s,int fg=white,int bg=night,int scale=1) {
    text(x,y,s,fg,bg,TC_DATUM,scale);
  }
  void clipped(int x,int y,const char* s,int width,int fg,int bg) {
    char buf[86];
    snprintf(buf,sizeof buf,"%s",s);
    size_t n=strlen(buf);
    if (d.textWidth(buf,2)>width) {
      while (n && (n>sizeof(buf)-4 || d.textWidth(buf,2)>width-16)) buf[--n]=0;
      strcat(buf,"...");
    }
    text(x,y,buf,fg,bg);
  }
  void title(const char* label,const char* hint) {
    box(0,0,320,27,panel);
    text(10,5,label,white,panel);
    text(309,5,hint,aqua,panel,TR_DATUM);
  }
  void start(const char* ap,const char* pass,const char* reason,bool fromMenu) {
    box(0,0,320,240,night);
    box(0,0,320,24,0);
    text(10,4,"Wi-Fi setup",aqua,0);
    text(99,4,fromMenu?"CHECK to exit":"Choose an option",dim,0);
    box(9,33,123,123,white); // 33 modules plus four white modules per edge
    mid(70,160,"Scan with phone",white);
    box(142,33,169,93,panel);
    text(152,41,"On this radio",mint,panel);
    text(152,66,"Press the",white,panel);
    text(152,85,"lower knob",white,panel);
    text(152,104,"to start",white,panel);
    text(146,135,"On a computer",aqua);
    text(146,154,"Use USB setup",white);
    box(9,182,302,1,blue);
    text(10,188,ap,white);
    char line[36]; snprintf(line,sizeof line,"Key   %s",pass);
    text(310,188,line,white,night,TR_DATUM);
    mid(160,205,"If needed, open 192.168.4.1",dim);
    if (*reason) clipped(10,222,reason,298,amber,night);
    else mid(160,222,fromMenu?"Returns after 60 s of inactivity":"No phone needed",mint);
  }
  // 48 x 54 pixels. Only the small illustration is animated.
  void motion(bool press,unsigned phase) {
    box(0,0,48,54,panel);
    if (press) {
      d.drawCircle(25,11,8,dim);
      d.fillCircle(25,36,13,blue);
      d.fillCircle(25,36,phase%6<3?10:7,mint);
      const int x=(phase%6<3?0:4);
      box(x,35,12,3,white);
      for(int n=0;n<6;n++) box(12+x-n,36-n,2,n*2+1,white);
    } else {
      d.drawCircle(23,26,18,aqua);
      d.fillCircle(23,26,14,blue);
      const int dx[]={-10,-7,0,7,10,7,0,-7};
      const int dy[]={0,-7,-10,-7,0,-7,-10,-7};
      d.fillCircle(23+dx[phase%8],26+dy[phase%8],3,white);
    }
  }
  void editor(const Setup& ui,bool reveal) {
    const bool name=ui.page==Page::Name;
    title(name?"Hidden network":"Wi-Fi password",name?"Name":"Connect");
    if (!name) clipped(11,33,ui.ssid,296,aqua,night);
    else text(11,33,"Network name (SSID)",aqua);
    const char* value=name?ui.ssid:ui.password;
    const int n=strlen(value);
    box(10,56,300,32,panel);
    char count[14];snprintf(count,sizeof count,"%d / %d",n,name?32:64);
    text(301,64,count,dim,panel,TR_DATUM);
    char buf[65]{};
    if (n) {
      if (name || reveal) strcpy(buf,value);
      else memset(buf,'*',n);
      const char* tail=buf;
      while (*tail && d.textWidth(tail,2)>204) ++tail;
      if (tail!=buf) text(15,64,"...",dim,panel);
      int x=tail==buf?18:32;
      // Font 2 substitutes a degree symbol for the grave accent.
      for (;*tail;tail++) {
        const char one[]={*tail,0};
        if (*tail==96) {
          for (int j=0;j<3;j++) box(x+1+j,66+j,2,1,white);
        } else text(x,64,one,white,panel);
        x+=d.textWidth(one,2);
      }
      volatile char* clear=buf;
      for(unsigned j=0;j<sizeof buf;j++) clear[j]=0;
    } else text(18,64,name?"Enter name":"Enter password",dim,panel);

    if (ui.message) clipped(12,93,ui.message,292,amber,night);
    else mid(160,93,name?"Enter the name exactly as written":
      ui.hidden?"Leave empty for an open network":"Hold top knob to show password",dim);
    for(int k=-3;k<=3;k++) {
      const int x=160+k*42;
      const char ch=Setup::keys[Setup::wrap(ui.cursor+k,Setup::keyCount)];
      const char item[]={ch,0};
      const auto bg=k?panel:mint;
      box(x-19,117,38,38,bg);
      if (ch==' ') mid(x,128,"Space",k?white:night,bg);
      else if (ch==96) {
        for(int j=0;j<3;j++) box(x-4+2*j,125+2*j,3,3,k?white:night);
      } else mid(x,120,item,k?white:night,bg,2);
    }
    text(15,162,ui.group(),mint);
    mid(173,162,"Turn to choose, press to add",white);
    mid(160,183,"1 Back     2 Delete     3 a / A / 1 / #",dim);
    box(10,205,300,30,blue);
    mid(160,212,name?"CHECK   Next":"CHECK   Connect",white,blue);
  }
  void manual(const Setup& ui,bool reveal=false) {
    box(0,0,320,240,night);
    if (ui.page==Page::List) {
      char pos[28]; snprintf(pos,sizeof pos,"%d / %d",ui.selected+1,ui.count+1);
      title("Choose your Wi-Fi",pos);
      box(9,32,302,54,panel);
      text(20,40,"Turn the lower knob",white,panel);
      text(20,60,"Press to select",mint,panel);
      const int base=ui.selected<4?0:ui.selected-3;
      for(int row=0;row<4 && base+row<=ui.count;row++) {
        const int j=base+row,y=92+row*28;
        const auto bg=j==ui.selected?mint:night, fg=j==ui.selected?night:white;
        box(9,y,302,26,bg);
        const bool extra=j==ui.count;
        clipped(17,y+5,extra?"Enter network name":ui.networks[j].name,224,fg,bg);
        text(301,y+5,extra?"Other":ui.networks[j].open?"Open":"Key",fg,bg,TR_DATUM);
      }
      mid(160,215,"1 Back       2 Scan again       3 Hidden",white);
    } else if (ui.page==Page::Scanning) {
      title("Wi-Fi setup","2.4 GHz");
      mid(160,95,"Looking for Wi-Fi",aqua);
      mid(160,209,"1 Back",dim);
    } else if (ui.page==Page::Joining || ui.page==Page::Saved || ui.open) {
      const bool done=ui.page==Page::Saved, joining=ui.page==Page::Joining;
      title("Wi-Fi setup",done?"Saved":joining?"Connecting":"Open network");
      clipped(14,72,ui.ssid,290,white,night);
      mid(160,106,done?"Connected. Restarting...":joining?"Checking connection...":"This network has no password.",mint);
      if (!done) mid(160,194,joining?"1 Cancel":"1 Back       CHECK   Connect",white);
      if (ui.message) clipped(12,148,ui.message,292,amber,night);
    } else editor(ui,reveal);
  }
};
}
