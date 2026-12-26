#include "../board/MnSpectrum.h"
#include "../board/Screen.h"
#include <cassert>
#include <algorithm>
using namespace Board;
int main(int argc,char** argv){
  Spectrum meter;
  Screen::Scroll scroll;
  int32_t pcm[2*1536]{};
  for(auto rate:{44100,48000,96000}){
    for(int bin:{2,16,80}){
      for(int i=0;i<1536;i++){
        pcm[2*i]=pcm[2*i+1]=int32_t(400000000.*sin(6.283185307*bin*i/(256.*((rate+8000)/16000))));
      }
      meter.tick(false);
      meter.feed(0,rate,pcm,512);
      meter.feed(0,rate,pcm+1024,1024);
      meter.tick(true);
      int loudest=std::max_element(meter.level,meter.level+16)-meter.level;
      assert(loudest==(bin==2?1:bin==16?8:14));
      assert(meter.level[loudest]>=18);
    }
  }
  memset(pcm,0,sizeof pcm);
  for(int n=0;n<32;n++) {meter.feed(0,48000,pcm,1024);meter.tick(true);}
  for(unsigned i=0;i<16;++i)assert(!meter.level[i] && !meter.cap[i]);
  FILE* frames=argc>1?fopen(argv[1],"wb"):nullptr;
  for(int t=0;t<400;t++){
    for(int i=0;i<1024;i++){
      double sample=0;
      for(int j=0;j<16;j++){
        double env=(1.+cos(0.18*t+0.93*j))*(1.+cos(0.51*t-0.64*j));
        sample+=sin(6.283185307*pow(1.37,j)*i/768)*env/(1.+j*0.08);
      }
      pcm[i*2]=pcm[i*2+1]=int32_t(28500000.*sample);
    }
    meter.feed(0,48000,pcm,1024);
    meter.tick(true);
    Screen::Content card{};
    card.playing=true; card.volume=38;
    Screen::label(card.source,15,"Radio");
    Screen::label(card.station,21,"FIP");
    card.playback(t<60?"Night Walk":"The quick brown fox jumps over the lazy dog",
      t<60?"Nova Quartet":"ABCDEFGHIJKLMNOPQRSTUVWXYZ 0123456789",t*80,scroll,meter.level,meter.cap);
    uint8_t line[128];
    for(int page=0;page<8;page++){
      card.row(page,line);
      if(frames && t<60) for(int bit=0;bit<8;bit++)
        for(uint8_t v:line) fputc((v>>bit)&1?255:0,frames);
    }
  }
  if(frames) fclose(frames);
  puts("PASS frequency bands, decay, silence, scrolling and OLED page bounds");
}
