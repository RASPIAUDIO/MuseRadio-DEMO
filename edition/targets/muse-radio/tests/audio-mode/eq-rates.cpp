// Standalone Q31 response test. Compile together with MuseEqualizer.cpp.
#include "MuseEqualizer.h"
#include <cassert>
#include <cmath>
#include <cstdio>
#include <vector>

static double gain(const MuseEqualizerSettings& settings, unsigned rate, unsigned hz, int level=100) {
    MuseEqualizer eq;
    eq.configure(settings,rate,level);
    std::vector<int32_t> stereo(2*rate);
    for (unsigned i=0;i<rate;++i) {
        stereo[2*i]=int32_t(0x10000000*std::sin(6.283185307179586*hz*i/rate));
        stereo[2*i+1]=-stereo[2*i];
    }
    const auto orig=stereo;
    eq.process(stereo.data(),rate);
    double before=0,after=0;
    for (unsigned i=rate/2;i<rate;++i) {
        assert(stereo[2*i] == -stereo[2*i+1]);
        before+=double(orig[2*i])*orig[2*i];
        after+=double(stereo[2*i])*stereo[2*i];
    }
    assert(after>0);
    return 10*std::log10(after/before);
}
int main() {
    for (unsigned rate : {44100,48000,88200,96000}) {
        for (size_t i=0;i<museEqCenters.size();++i) {
            MuseEqualizerSettings eq;
            eq.enabled=1;
            eq.bands[i]=-6;
            assert(std::abs(gain(eq,rate,museEqCenters[i])+6.0)<0.2);
        }
        MuseEqualizerSettings loud;
        loud.loudness=1;
        assert(std::abs(gain(loud,rate,31))<0.001);
        assert(gain(loud,rate,31,10)-gain(loud,rate,1000,10)>4.0);
        std::printf("%u Hz: 10 center frequencies, channels, loudness OK\n",rate);
    }
}
