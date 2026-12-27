"""Replay a synthetic keyword through the exact Luxe overload path at half speed."""
from pathlib import Path
import argparse, subprocess, tempfile, wave
import numpy as np

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("phrase",type=Path)
    parser.add_argument("out",type=Path)
    parser.add_argument("--overlap",action="store_true",
                        help="Start a false energy window while the half-speed worker is busy")
    parser.add_argument("--delay-ms",type=int,default=2000,choices=range(1000,4501,500),
                        help="Delay between the initial burst and keyword in the overlap test")
    args=parser.parse_args()
    with wave.open(str(args.phrase),"rb") as wav:
        assert wav.getparams()[:3]==(1,2,16000)
        phrase=np.frombuffer(wav.readframes(wav.getnframes()),dtype='<i2')
    source=(Path(__file__).resolve().parents[1]/'app/LuxeVoice.h').read_text()
    history=source[source.index('struct WakeHistory {'):source.index('static WakeHistory* history;')]
    test=r"""
#include <atomic>
#include <algorithm>
#include <cstring>
#include <cstdlib>
#include <cstdio>
#include <cassert>
std::atomic<bool> lite{};
std::atomic<unsigned> retries{},overloads{},windows{},pendingFrames{},floorLevel{},windowPeak{};
namespace MuseWake {
unsigned depth=10;
unsigned queued(){return depth;}
void feed(const int16_t* p){assert(++depth<=10);fwrite(p,2,160,stdout);}
}
""" + history + r"""
int main(){
    WakeHistory h{};
    int16_t frame[160];
    int time=0;
    while(fread(frame,2,160,stdin)==160){
        h.update(frame);
        if((++time%2)==0 && MuseWake::depth)--MuseWake::depth;
    }
    fprintf(stderr,"windows=%u pending=%u max=%u overflows=%u\n",unsigned(windows),unsigned(pendingFrames),unsigned(windowPeak),unsigned(retries));
    assert(windows && !retries && !pendingFrames && lite);
}
"""
    with tempfile.TemporaryDirectory() as td:
        binary=Path(td)/'tester'
        subprocess.run(['g++','-std=c++17','-x','c++','-O2','-o',str(binary),'-'],input=test.encode(),check=True)
        rng=np.random.default_rng(42)
        noise=rng.normal(0,80,16000*11)
        clean=np.zeros_like(noise)
        start=32000
        if args.overlap:
            # At t=2 s the burst opens a window. The phrase can start
            # before that window closes, while it drains, or after it.
            clean[32000:35200]=1000*np.sin(np.arange(3200)*2*np.pi*440/16000)
            start+=args.delay_ms*16
        clean[start:start+len(phrase)]=phrase.astype(float)*2100/max(abs(phrase))
        samples=(noise+clean).astype('<i2')
        result=subprocess.run([binary],input=samples.tobytes(),stdout=subprocess.PIPE,check=True)
        assert len(result.stdout)>=2*160*140
        if args.overlap:
            assert len(result.stdout)>=2*160*270
        # Compare the spoken portion only. The fixture has trailing silence
        # which may legitimately extend beyond the end of the window.
        heard=np.frombuffer(result.stdout,dtype='<i2').astype(float)
        p=phrase.astype(float)
        voiced=np.flatnonzero(abs(p)>max(abs(p))*.01)
        p=p[voiced[0]:voiced[-1]+1]
        assert len(heard)>=len(p)>0
        dots=np.fft.irfft(np.fft.rfft(heard)*np.fft.rfft(p,len(heard)).conj(),n=len(heard))
        index=int(np.argmax(dots[:len(heard)-len(p)+1]))
        corr=float(np.corrcoef(heard[index:index+len(p)],p)[0,1])
        print("Keyword correlation",round(corr,3))
        assert corr>.65,corr
        with wave.open(str(args.out),'wb') as out:
            out.setparams((1,2,16000,0,'NONE','NONE'))
            out.writeframes(result.stdout)

if __name__=='__main__':main()
