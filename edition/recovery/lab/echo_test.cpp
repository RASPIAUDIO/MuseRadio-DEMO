#include <cassert>
#include <random>
#include <cstdio>
#include "Echo.h"
// Deterministic reference with short reflections, plus idle-clock bypass.
void simulate(bool white) {
 MuseWake::Echo e;
 assert(e.init());e.enabled=true;
 std::mt19937 rng(44);
 int16_t hist[4096]={};
 double orig=0,res=0;
 int n=0;
 for(unsigned b=0;b<610;b++){
    int32_t pcm[960];
    int16_t mic[160];
    for(int i=0;i<160;i++,n++){
       int z=int(rng()%16000)-8000;
       if (!white) z=(z+3*hist[(n-1)&4095])/4;
       hist[n&4095]=z;
       for(int a=0;a<6;a++) pcm[6*i+a]=z*65536;
       mic[i]=hist[(n-545)&4095]/8+hist[(n-576)&4095]/32;
    }
    e.write(5,48000,pcm,480);
    assert(e.head==160*(b+1));
    e.process(mic,e.head,e.discontinuity,[&](int16_t *d,unsigned len){
        if(b>450)for(unsigned j=0;j<len;j++){
            orig+=double(mic[j])*mic[j];res+=double(d[j])*d[j];
        }
    });
 }
 printf("Lag %u, blocks %u, resync %u, simulated reduction %.2fdB\n",e.alignment.load(),e.processed.load(),e.slips.load(),10*log10(orig/res));
 assert(e.alignment==545 && e.processed>500 && res<orig*.02);
 int16_t silentRef[160]={};
 for(int j=0;j<20;j++){
    e.process(silentRef,e.head,e.discontinuity,[&](int16_t *d,unsigned len){if(j>6)assert(d==silentRef);});
 }
 assert(!e.synced); free(e.buf);
}
int main() { simulate(false); simulate(true); }
