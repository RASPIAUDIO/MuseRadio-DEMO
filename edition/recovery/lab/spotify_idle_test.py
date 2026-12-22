"""Exercise the actual queue worker and CDN decision with fake tracks and time."""
from pathlib import Path
import tempfile
import subprocess

source = (Path(__file__).resolve().parents[2] /
          'targets/muse-radio/third_party/cspot/cspot/src/TrackQueue.cpp').read_text()
worker = source[source.index('void TrackQueue::runTask()'):source.index('void TrackQueue::stopTask()')]
step = source[source.index('void TrackQueue::processTrack('):source.index('bool TrackQueue::queueNextTrack(')]
stub = r'''
#include <cassert>
#include <chrono>
#include <deque>
#include <memory>
#include <mutex>
#include <string>
struct QueuedTrack {
  enum class State {QUEUED, KEY_REQUIRED, CDN_REQUIRED, READY};
  State state = State::QUEUED;
  int loads = 0;
  template<class... Ts> void stepLoadMetadata(Ts&&...) {state=State::KEY_REQUIRED;}
  template<class... Ts> void stepLoadAudioFile(Ts&&...) {state=State::CDN_REQUIRED;}
  void stepLoadCDNUrl(const std::string& k) {assert(k=="fixture"); loads++; state=State::READY;}
};
struct Session {
  int calls = 0;
  bool expired = false;
  std::string getAccessKey() { calls++; return "fixture"; }
  bool isExpired() { return expired; }
};
constexpr unsigned MAX_TRACKS_PRELOAD = 1;
struct TrackQueue {
  void runTask();
  void processTrack(std::shared_ptr<QueuedTrack> track);
  void queueNextTrack(unsigned) {}
  bool isRunning = false;
  std::mutex runningMutex;
  std::mutex tracksMutex;
  int currentTracksIndex = -1, pbTrack=0, pbEpisode=0;
  std::deque<std::shared_ptr<QueuedTrack>> preloadedTracks;
  std::chrono::steady_clock::time_point retryAccessAfter{};
  Session session;
  Session *accessKeyFetcher = &session;
  TrackQueue *processSemaphore = this;
  int count=0;
  void twait(int) { if (++count == 101) { isRunning=false; count=0; } }
};
'''
test = r'''
int main(){
  TrackQueue q;
  q.runTask();
  assert(q.session.calls==0);
  q.currentTracksIndex=0;
  q.runTask();
  assert(q.session.calls==0);
  auto t=std::make_shared<QueuedTrack>();
  q.preloadedTracks.push_back(t);
  q.session.expired=true;
  q.runTask();
  assert(q.session.calls==1 && t->loads==0);
  q.session.expired=false;
  q.runTask();
  assert(q.session.calls==1 && t->loads==0);
  q.retryAccessAfter={};
  q.runTask();
  assert(q.session.calls==2 && t->loads==1);
  q.runTask();
  assert(q.session.calls==2 && t->loads==1);
}
'''
with tempfile.TemporaryDirectory() as folder:
    binary = Path(folder) / 'idle-test'
    subprocess.run(['g++', '-std=c++17', '-O2', '-x', 'c++', '-', '-o', str(binary)],
                   input=stub + worker + step + test, text=True, check=True)
    subprocess.run([str(binary)], check=True)
print('PASS idle, empty, expired, cooldown, resumed and ready Spotify queues')
