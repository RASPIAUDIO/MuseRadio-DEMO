"""Run the player's actual button and remote handlers against a controlled clock."""
from pathlib import Path
import os
import subprocess
import tempfile

src = (Path(__file__).resolve().parents[1] / "ota/MuseUpdates.cpp").read_text()
handlers = src[src.index("enum Phase"):src.index("void scan()")].replace("Release candidate{};", "")
handlers += src[src.index("bool museUpdateOwnsDial()"):src.index("void museUpdateService(")]
harness = r'''
#include <atomic>
#include <cassert>
#include <cstdint>
#include <initializer_list>
static uint32_t clockMs;
uint32_t millis() { return clockMs; }
namespace MuseRemote {
enum class Key { Ok, Mute, Back, Other };
struct Event { Key key; uint32_t started, duration; bool custom; };
}
''' + handlers + r'''
int main(){
    using MuseRemote::Key;
    for (uint32_t start : {1000u, 0xfffffe80u}) {
        phase=Available;
        paintedPhase=Idle;
        drawnAt=clockMs=start;
        assert(!museUpdateTune(100));
        paintedPhase=Available;
        clockMs+=1800;
        assert(museUpdateTune(1600) && phase==Available);
        assert(museUpdateTune(80) && phase==Review && museUpdateOwnsDial());
        assert(museUpdateTune(70) && phase==Review);
        paintedPhase=Review;
        drawnAt=clockMs;
        clockMs+=160;
        assert(museUpdateTune(80) && phase==Review);
        clockMs+=1000;
        assert(museUpdateRemote({Key::Ok,clockMs-1200,40,false}) && phase==Review);
        assert(museUpdateRemote({Key::Ok,clockMs-50,50,true}) && phase==Review);
        assert(museUpdateTune(1050) && phase==Review);
        assert(museUpdateTune(80) && phase==Accept);
        phase=Review;
        clockMs=drawnAt+45000;
        assert(museUpdateTune(80) && phase==Review);
        assert(museUpdateLater() && phase==Later && !museUpdateOwnsDial());
        assert(!museUpdateLater());
        phase=paintedPhase=Available;
        drawnAt=clockMs;
        clockMs+=500;
        assert(museUpdateRemote({Key::Ok,clockMs-40,40,false}) && phase==Review);
        paintedPhase=Review;
        drawnAt=clockMs;
        clockMs+=600;
        assert(museUpdateRemote({Key::Back,clockMs-40,40,false}) && phase==Later);
        phase=Review;
        assert(museUpdateRemote({Key::Ok,clockMs-40,40,false}) && phase==Accept);
        phase=paintedPhase=Available;
        assert(museUpdateLater() && phase==Later);
    }
}
'''
with tempfile.TemporaryDirectory() as work:
    binary = Path(work) / ("ota.exe" if os.name == "nt" else "ota")
    subprocess.run([os.environ.get("CXX", "g++"), "-std=c++17",
                    "-Wall", "-x", "c++", "-", "-o", str(binary)], input=harness, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print("PASS OTA short clicks, bounce, hold, timeout, IR, cancellation and clock wrap")
