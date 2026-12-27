#pragma once

#include <stdint.h>
#include <stdio.h>
#include <string.h>

namespace Board {
// 128x64 SH1106. Render a page at a time, keeping a single 1 KiB shadow
// for change detection. Each glyph contains five vertical columns, LSB up.
namespace Screen {
inline const uint8_t* glyph(char c) {
  static const char keys[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-./:!?'+&()_%";
  static const uint8_t font[][5] = {
    {}, {126,9,9,9,126}, {127,73,73,73,54}, {62,65,65,65,34},
    {127,65,65,34,28}, {127,73,73,73,65}, {127,9,9,9,1}, {62,65,73,73,122},
    {127,8,8,8,127}, {65,65,127,65,65}, {32,64,65,63,1}, {127,8,20,34,65},
    {127,64,64,64,64}, {127,2,12,2,127}, {127,4,8,16,127}, {62,65,65,65,62},
    {127,9,9,9,6}, {62,65,81,33,94}, {127,9,25,41,70}, {38,73,73,73,50},
    {1,1,127,1,1}, {63,64,64,64,63}, {15,48,64,48,15}, {63,64,56,64,63},
    {99,20,8,20,99}, {3,4,120,4,3}, {97,81,73,69,67},
    {62,81,73,69,62}, {0,66,127,64,0}, {66,97,81,73,70}, {34,65,73,73,54},
    {24,20,18,127,16}, {39,69,69,69,57}, {62,73,73,73,48}, {1,1,113,9,7},
    {54,73,73,73,54}, {6,73,73,73,62}, {8,8,8,8,8}, {0,96,96,0,0},
    {64,32,8,4,1}, {0,0,54,0,0}, {0,0,95,0,0}, {2,1,81,9,6},
    {0,0,3,0,0}, {8,8,62,8,8}, {54,73,85,34,80}, {0,28,34,65,0},
    {0,65,34,28,0}, {64,64,64,64,64}, {67,35,8,98,97}
  };
  static_assert(sizeof font / sizeof font[0] == sizeof keys - 1);
  const char* at = strchr(keys, c);
  return font[at && c ? at - keys : 0];
}

// Keep accented station names readable. Unsupported UTF-8 characters
// consume one glyph each, never one glyph for each byte of a code point.
inline void label(char* dst, unsigned max, const char* src) {
  auto p = reinterpret_cast<const uint8_t*>(src);
  while (p && *p && max--) {
    uint8_t c = *p++;
    if (c >= 'a' && c <= 'z') c -= 32;
    if (c >= 128) {
      if (c == 0xc3 && (*p & 0xc0) == 0x80) {
        static const char latin[] = "AAAAAAACEEEEIIIIDNOOOOOXOUUUUYPS"
                                    "AAAAAAACEEEEIIIIDNOOOOO/OUUUUYPY";
        c = latin[*p & 63];
      } else c = ' ';
      while ((*p & 0xc0) == 0x80) ++p;
    }
    *dst++ = static_cast<char>(c);
  }
  *dst = 0;
}

inline void text(uint8_t* row, int x, const char* value, int half = -1) {
  const int width = half < 0 ? 6 : 12;
  for (; *value && x + width <= 128; ++value, x += width) {
    const uint8_t* mark = glyph(*value);
    if (half < 0) { memcpy(row + x, mark, 5); continue; }
    for (int i = 0; i < 5; ++i) {
      uint8_t bits = 0;
      for (int j = 0; j < 4; ++j)
        if (mark[i] & (1 << (4 * half + j))) bits |= 3 << (2 * j);
      row[x + 2*i] = row[x + 2*i + 1] = bits;
    }
  }
}

struct Scroll {
  char song[129]{}, artist[81]{};
  uint32_t since=0;
  void update(const char* line,const char* performer,uint32_t now) {
    char a[129],b[81];
    label(a,128,line); label(b,80,performer);
    if(strcmp(song,a)||strcmp(artist,b)){
      strcpy(song,a); strcpy(artist,b); since=now;
    }
  }
};

inline void ticker(uint8_t* out,const char* s,uint32_t elapsed,int half) {
  const int n=strlen(s);
  if(half>=0 && n<=10) {text(out,64-6*n,s,half);return;}
  int x=n<=21?64-3*n:1;
  if (n>21) {
    int extra=6*n-128;
    int pos=int((elapsed/80)%(extra+36))-18;
    x=pos<0?0:pos>extra?-extra:-pos;
  }
  for(;*s && x<128;s++,x+=6) {
    if(x<-4) continue;
    const uint8_t* mark=glyph(*s);
    for(int col=0;col<5;col++) if(unsigned(x+col)<128) {
      uint8_t bits=mark[col];
      if(half>=0) {
        bits=0;
        for(int j=0;j<4;j++) if(mark[col]&(1<<(4*half+j))) bits|=3<<(2*j);
      }
      out[x+col]=bits;
    }
  }
}
// Render actual OLED pages without a second framebuffer. Keep all six
// digits, including leading zeroes, and separate the two groups of three.
inline void pairingPage(uint8_t* out,int page,const char* value,bool pin) {
  const int count=strlen(value);
  const int sx=pin?3:2, sy=pin?4:3;
  const int gap=pin?4:1;
  const int width=count*5*sx+(count-1)*gap+(pin?6:0);
  const int top=pin?17:21;
  const char* heading=pin?"SENDSPIN":"BLUETOOTH";
  const char* footer=pin?"PAIRING CODE":"SELECT THIS DEVICE";
  if(page==0) text(out,64-3*strlen(heading),heading);
  else if(page==7) text(out,64-3*strlen(footer),footer);
  else {
    int x=(128-width)/2;
    for(int i=0;i<count;++i) {
      if(pin && i==3) x+=6;
      const auto* mark=glyph(value[i]);
      for(int col=0;col<5;col++,x+=sx) {
        uint8_t bits=0;
        for(int bit=0;bit<8;bit++) {
          const int y=page*8+bit-top;
          if(y>=0 && y<7*sy && (mark[col]&(1<<(y/sy)))) bits|=1<<bit;
        }
        if(x>=0 && x+sx<=128) memset(out+x,bits,sx);
      }
      x+=gap;
    }
  }
}

struct Content {
  char source[16], station[22], title[43];
  int volume;
  bool playing, browsing;
  const Scroll* track=nullptr;
  const uint8_t *bars=nullptr,*caps=nullptr;
  uint32_t elapsed=0;
  void playback(const char* song,const char* artist,uint32_t now,Scroll& scroll,
                const uint8_t* levels,const uint8_t* peaks) {
    const bool radio=!strcmp(source,"RADIO");
    const bool hasSong=song && *song;
    if(radio && hasSong) { memcpy(source,station,15); source[15]=0; }
    scroll.update(hasSong?song:radio?station:source,artist,now);
    elapsed=now-scroll.since;
    track=&scroll; bars=levels; caps=peaks;
  }
  void row(int page, uint8_t* out) const {
    memset(out, 0, 128);
    if(!track && !strcmp(station,"PAIRING CODE") && !strcmp(source,"SENDSPIN")
       && strlen(title)==6 && strspn(title,"0123456789")==6) {
      pairingPage(out,page,title,true);
      return;
    }
    if(!track && !strcmp(station,"PAIR NOW") && !strcmp(source,"BLUETOOTH")
       && strlen(title)==11 && !strncmp(title,"MNCAST-",7)) {
      pairingPage(out,page,title,false);
      return;
    }
    if (page == 0) {
      static const uint8_t play[] = {127,62,28,8}, pause[] = {127,127,0,127,127};
      if (playing) memcpy(out, play, sizeof play);
      else memcpy(out, pause, sizeof pause);
      text(out, 9, source);
      char level[6];
      snprintf(level, sizeof level, "%3d%%", volume);
      text(out, 104, level);
    } else if(track) {
      if(page<=2) ticker(out,track->song,elapsed,page-1);
      else if(page==3) ticker(out,track->artist,elapsed,-1);
      else {
        if(page==4) memset(out,2,128);
        for(int i=0;i<16;i++){
          uint8_t pixels=0;
          for(int y=0;y<8;y++){
            int height=63-8*page-y;
            if(height<bars[i] || (caps[i]>bars[i]+1 && height==caps[i])) pixels|=1<<y;
          }
          for(int j=1;j<=6;j++) out[8*i+j]|=pixels;
        }
      }
    } else if (page == 1) {
      memset(out, 8, 128);
    } else if (page == 2 || page == 3) {
      int n = strlen(station);
      if (n <= 10) text(out, 64 - n*6, station, page - 2);
      else if (page == 2) text(out, 64 - n*3, station);
    } else if (page == 4 || (page == 5 && strlen(title) > 21)) {
      text(out, 1, title + 21*(page - 4));
    } else if (page == 7) {
      text(out, 0, browsing ? "TUNE" : "VOL");
      for (int i = 0; i < 100; ++i) out[i + 28] = i < volume ? 62 : 8;
    }
  }
};
}  // namespace Screen
}  // namespace Board
