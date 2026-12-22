// Build with -DMUSE_EQ_HOST_TEST -DENABLE_MUSE_LMS=1 and MuseEqualizer.cpp.
#include "MuseVolume.h"
#include "MuseEqualizer.h"
#include <cassert>
#include <cmath>
#include <cstdio>

int main() {
  MuseEqualizerSettings zero{};
  assert(museIsBalanced(museStartupEq(zero,false)));
  assert(!museStartupEq(zero,true).enabled);
  auto custom=zero;
  custom.bands[3]=3;
  assert(museStartupEq(custom,false).bands==custom.bands);
  custom=zero; custom.loudness=1;
  assert(museStartupEq(custom,false).loudness);
  custom=museBalanced; custom.loudness=1;
  assert(!museIsBalanced(custom));
  custom=museBalanced; custom.bands[0]=1;
  assert(!museIsBalanced(custom));
  using namespace MuseVolume;
  for(bool desk:{false,true}) {
    int previous=1000;
    for(int v=0;v<=100;++v) {
      auto g=gain(v,desk);
      if(!v){assert(g.muted && !g.analog);continue;}
      assert(!g.muted && g.analog<=maxAnalog && g.analog>=minAnalog);
      int loss=(maxAnalog-g.analog)*3+g.attenuation;
      assert(loss>=0 && loss<previous);
      assert(loss==halfDbFromMax(v)-(desk?deskTrim(v):0));
      previous=loss;
    }
    assert(previous==0);
  }
  assert(deskTrim(36)==8 && deskTrim(94)==8 && !deskTrim(100));
  assert(gain(101,true).analog==maxAnalog && !gain(101,true).attenuation);
  std::puts("PASS 101 levels, both paths, mute, max, migration, custom and loudness");
  for(int rate:{44100,48000,88200,96000}) {
    double maxDb=-100, average=0; int middle=0;
    for(int n=0;n<=120;++n) {
      double f=1000*std::exp2((n-60)/12.);
      if(f>=rate*.49)continue;
      MuseEqualizer eq;
      eq.configure(museBalanced,rate,36);
      double in=0,out=0;
      for(int i=0;i<rate/4;++i){
        int32_t x=int32_t(std::sin(i*6.283185307179586*f/rate)*.92*2147483647.);
        int32_t p[2]={x,-x};
        eq.process(p,1);
        assert(p[0]!=INT32_MIN && p[0]!=INT32_MAX && p[0]==-p[1]);
        if(i>rate/8){in+=double(x)*x;out+=double(p[0])*p[0];}
      }
      double db=10*std::log10(out/in);
      if(db>maxDb)maxDb=db;
      if(n>=36 && n<=84){average+=db;++middle;}
    }
    average/=middle;
    std::printf("PASS %d Hz: max EQ %.3f dB, mean 250 Hz to 4 kHz %.3f dB, with trim %.3f dB\n",rate,maxDb,average,average+4);
    assert(maxDb<=.02 && std::abs(average+4)<.65);
  }
}
