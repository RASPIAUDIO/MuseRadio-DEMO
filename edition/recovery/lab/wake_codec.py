"""Synthetic Assist input for MUSE_TEST_WAKE. Never accesses a live microphone."""
import math, os, runpy, struct, sys
from pathlib import Path
tools=Path(sys.argv.pop(1))
sys.path.insert(0,str(tools))
from cosim_tcp.devices import i2s
voice=Path(os.environ['MUSE_TEST_WAKE']).read_bytes()
samples=struct.unpack('<%dh'%(len(voice)//2),voice)
start=None
reply=None
weak=bool(os.getenv("MUSE_TEST_QUIET_REPLY"))
def phrase(first,frames,rate,channels,bits):
    global start,reply
    if reply is None and Path("reply").exists(): reply=first
    if start is None and Path('speak').exists():
        start=first
        print('Synthetic wake phrase',rate,channels,bits,flush=True)
    if start is None:return bytes(frames*channels*(bits//8))
    def sample(i):
        if reply is not None:
            k=(i-reply)*16000//rate
            if weak:
                # A 120 ms low-level word, a 1 s hesitation, then a soft tail.
                if 2400<=k<4320 or 20320<=k<22720:
                    return round(75*math.sin(2*math.pi*550*k/16000))
            elif 0<=k<14400:
                return round(8800*math.sin(2*math.pi*550*k/16000))
        j=(i-start)*16000//rate
        if 0<=j<len(samples):return samples[j]
        if len(samples)+2800<=j<len(samples)+16900:
            return round(9500*math.sin(2*math.pi*660*j/16000))
        return 0
    fmt={2:'<h',4:'<i'}[bits//8]
    return b''.join(struct.pack(fmt,sample(n)<<(bits-16))*channels for n in range(first,first+frames))
i2s.tone=phrase
sys.argv[0]=str(tools/'cosim-tcp.py')
runpy.run_path(sys.argv[0],run_name='__main__')
