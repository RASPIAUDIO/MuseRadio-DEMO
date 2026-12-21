#include <cassert>
#include <random>
#include <cstdio>
#include "Echo.h"
#include "../../targets/muse-radio/RadioV01/MuseHASpeech.h"
// Deterministic reference with short reflections, plus idle-clock bypass.
void simulate(bool white, unsigned backlog=0) {
 MuseWake::Echo e;
 assert(e.init());e.enabled=true;
 std::mt19937 rng(44);
 int16_t hist[4096]={};
 double orig=0,res=0;
 int n=0;
 int16_t frames[39][160];
 assert(backlog<39);
 for(unsigned b=0;b<610;b++){
    int32_t pcm[960];
    auto input=frames[b%39];
    for(int i=0;i<160;i++,n++){
       int z=int(rng()%16000)-8000;
       if (!white) z=(z+3*hist[(n-1)&4095])/4;
       hist[n&4095]=z;
       for(int a=0;a<6;a++) pcm[6*i+a]=z*65536;
       input[i]=hist[(n-545)&4095]/8+hist[(n-576)&4095]/32;
    }
    e.write(5,48000,pcm,480);
    assert(e.head==160*(b+1));
    if (b<backlog) continue;
    auto mic=frames[(b-backlog)%39];
    e.process(mic,e.head-backlog*160,e.discontinuity,[&](int16_t *d,unsigned len){
        if(b>450)for(unsigned j=0;j<len;j++){
            orig+=double(mic[j])*mic[j];res+=double(d[j])*d[j];
        }
    });
 }
 printf("Lag %u, blocks %u, resync %u, simulated reduction %.2fdB\n",e.alignment.load(),e.processed.load(),e.slips.load(),10*log10(orig/res));
 // This pre-decimated mic skips the 3-frame (1 sample at 16 kHz) TX FIR delay.
 assert(e.alignment==545-1 && e.processed>500 && res<orig*.02);
 int16_t silentRef[160]={};
 for(int j=0;j<20;j++){
    e.process(silentRef,e.head,e.discontinuity,[&](int16_t *d,unsigned len){if(j>6)assert(d==silentRef);});
 }
 assert(!e.synced); free(e.buf);
}
// The player delivers decoded frames in bursts, so the latest TX sample
// can temporarily fall behind RX. Exercise the worker's two-frame delay,
// a real RX discontinuity and speech that is independent of the speaker.
void simulateBursts(){
 MuseWake::Echo e;
 assert(e.init());e.enabled=true;
 std::mt19937 rng(31);
 static int16_t signal[160*800]{};
 for (int i=1;i<160*800;i++)signal[i]=(3*int(signal[i-1])+int(rng()%26000)-13000)/4;
 unsigned published=0,frames=0;
 double raw=0,clean=0,near=0,err=0;
 unsigned ends[3]{},gens[3]{};
 for(unsigned t=0;t<795;t++){
    // Alternating playback callbacks, up to 384 mono samples per write.
    while(published+384<=(t+1)*160){
       int32_t pcm[384*6];
       for(int i=0;i<384*6;i++)pcm[i]=int(signal[published+i/6])*65536;
       e.write(1,48000,pcm,384*3);
       published+=384;
    }
    ends[t%3]=e.head;gens[t%3]=e.discontinuity;
    if(t<6) continue;
    const unsigned frame=t-2;
    const int delay=frame<360?280:216;
    int16_t mic[160],voice[160];
    const bool speech=frame>=630 && frame<680;
    for(int i=0;i<160;i++){
       const int n=frame*160+i-delay;
       voice[i]=speech ? int(rng()%3400)-1700 : 0;
       mic[i]=signal[n]/3+signal[n-33]/8+signal[n-85]/12+voice[i];
    }
    e.process(mic,ends[frame%3],gens[frame%3],[&](int16_t* out,unsigned count){
       assert(count==160);
       frames++;
       for(unsigned i=0;i<count;i++){
          if(speech){
             near+=double(voice[i])*voice[i];
             err+=double(out[i]-voice[i])*(out[i]-voice[i]);
          }else if((frame>=180 && frame<360) || (frame>=510 && frame<630)){
             raw+=double(mic[i])*mic[i];
             clean+=double(out[i])*out[i];
          }
       }
    });
 }
 printf("Burst TX, slips %u, attenuation %.1f dB, speech error %.3f\n",
        e.slips.load(),10*log10(raw/clean),err/near);
 assert(frames==789 && raw>0 && near>0 && clean<.09*raw && err<.25*near);
 free(e.buf);
}
// The speaker runs at 44.1 or 48 kHz. Use direct 48 kHz frames
// when the detector owns the mic. A fixed path must not sound like
// periodically shifting the microphone by one sample at the 16 kHz boundary.
void simulateRate(unsigned rate, bool sharedUsb=false) {
 const unsigned captureRate=sharedUsb ? 44100 : rate;
 MuseWake::Echo e;
 assert(e.init());e.enabled=true;
 MuseHA::Mono mono;
 double raw=0,res=0;
 int16_t block[160];
 std::mt19937 rng(123);
 static float source[480*600]={};
 for(unsigned i=1;i<rate*6;i++) source[i]=.74f*source[i-1]+float(int(rng()%8000)-4000);
 for(unsigned b=0;b<600;b++){
    int32_t pcm[960];
    int16_t mic[960];
    for(unsigned i=0;i<rate/100;i++){
       const int x=std::clamp(int(source[b*(rate/100)+i]),-32767,32767);
       pcm[2*i]=pcm[2*i+1]=x*65536;
    }
    for(unsigned i=0;i<captureRate/100;i++){
       // Include a fractional propagation delay and, when shared, the
       // linear interpolation from the 48 kHz codec into USB frames.
       const double t=(captureRate/100*b+i)*double(rate)/captureRate-rate*.035;
       const int j=int(t);
       const float v=j<1?0.f:source[j-1]*float(1-(t-j))+source[j]*float(t-j);
       mic[2*i]=mic[2*i+1]=int16_t(v*.4f);
    }
    e.write(5,rate,pcm,rate/100);
    unsigned n=0;
    mono.convert(reinterpret_cast<uint8_t*>(mic),4*(captureRate/100),[&](int16_t x){assert(n<160);block[n++]=x;},true,captureRate==48000);
    assert(n==160);
    e.process(block,e.head,e.discontinuity,[&](int16_t* d,unsigned len){
        if(b>250)for(unsigned j=0;j<len;j++){
            raw+=double(block[j])*block[j];res+=double(d[j])*d[j];
        }
    });
 }
 printf("I2S %u Hz, mic %u Hz, %.2f dB\n",rate,captureRate,10*log10(raw/res));
 assert(raw>0 && res<raw*.02);
 free(e.buf);
}

int main() { simulateRate(44100); simulateRate(48000); simulateRate(48000,true); simulate(false); simulate(true); simulate(false,38); simulate(true,38); simulateBursts(); }
