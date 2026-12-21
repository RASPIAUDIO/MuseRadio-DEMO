"""Host regression using the real display and front-panel dispatch blocks."""
from pathlib import Path
import tempfile
import subprocess

lab=Path(__file__).resolve().parent
src=(lab.parents[1]/'targets/muse-radio/RadioV01/RadioV01.ino').read_text(encoding="utf8")
start=src.index('static void servicePlaybackDisplay(bool canDraw)\n{')
display=src[start:src.index('  audioPlaybackWatchSpectrum(canDraw',start)]
begin=src.index('  if (audioInfoVisible && !BSettings')
buttons=src[begin:src.index('  if (!captivePortalApReady) {',begin)]
code="""
#include <atomic>
#include <cassert>
#include <cstdio>
std::atomic<bool> audioInfoToggle,checkTapPending;
bool audioInfoVisible,BSettings,captivePortalApReady,CLICK1B,CLICK2B,button2;
bool consumeAdcButtonEvent(int n) {
  if(n==1 && button2){button2=false;return true;}
  return false;
}
void displayON(){}
"""+display+"}\nvoid handleKeys(){\n"+buttons+"""
}
int main(){
  audioInfoToggle=true;servicePlaybackDisplay(true);assert(audioInfoVisible);
  button2=true;handleKeys();servicePlaybackDisplay(true);assert(!audioInfoVisible&&!button2);
  audioInfoToggle=true;servicePlaybackDisplay(true);assert(audioInfoVisible);
  servicePlaybackDisplay(false);
  button2=true;handleKeys();
  assert(consumeAdcButtonEvent(1));
  servicePlaybackDisplay(false);servicePlaybackDisplay(true);
  assert(!audioInfoVisible);
  puts("PASS PR 6: diagnostics close normally, preset 2 survives the station scroller");
}
"""
with tempfile.TemporaryDirectory() as d:
    binary=Path(d)/'test'
    for name in ['b41_test.cpp','remote_test.cpp',None]:
        cmd=['g++','-std=c++17','-o',binary]
        cmd+=[lab/name,'-Wall','-Wextra','-Werror'] if name else ['-x','c++','-']
        subprocess.run(cmd,input=code.encode() if not name else None,check=True)
        subprocess.run([binary],check=True)
