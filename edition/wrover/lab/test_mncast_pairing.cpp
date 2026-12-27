// Build on the host. Optionally dump raw 128 x 64 grayscale OLED frames.
#include "../board/Screen.h"
#include <cassert>
#include <cstdio>
using namespace Board::Screen;

static void check(const char* value,bool pin,FILE* file=nullptr) {
  Content c{};
  label(c.source,15,pin?"Sendspin":"Bluetooth");
  label(c.station,21,pin?"Pairing code":"Pair now");
  label(c.title,42,value);
  uint8_t rows[8][128];
  for(int p=0;p<8;p++) c.row(p,rows[p]);
  const int sx=pin?3:2, sy=pin?4:3, gap=pin?4:1;
  const int top=pin?17:21;
  int start=pin?6:4;
  for(int y=0;y<64;y++) {
    for(int x=0;x<128;x++) {
      bool pixel=rows[y/8][x]&(1<<(y%8));
      if(file) fputc(pixel?255:0,file);
      if(y<8 || y>=56) continue;
      bool expected=false;
      int left=start;
      for(int i=0;c.title[i];i++) {
        if(pin && i==3) left+=6;
        if(x>=left && x<left+5*sx && y>=top && y<top+7*sy)
          expected=glyph(c.title[i])[(x-left)/sx]&(1<<((y-top)/sy));
        left+=5*sx+gap;
      }
      assert(pixel==expected);
    }
  }
}

int main(int argc,char** argv) {
  FILE* f=argc>1?fopen(argv[1],"wb"):nullptr;
  check("012345",true,f);
  check("MnCast-DAC6",false,f);
  check("678901",true);
  check("000000",true);
  check("MnCast-0000",false);
  if(f) fclose(f);
  puts("PASS 28 px PIN, leading zeros, 21 px Bluetooth name and OLED bounds");
}
