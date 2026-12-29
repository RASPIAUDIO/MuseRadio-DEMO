#pragma once
#include <cstdint>
#include <cstddef>
namespace MuseWake {
// Off, Okay Nabu, Hey Mycroft, Hey Jarvis. Action 0 = Assist, 1..3 = presets, 4 = pause.
// Stop 0 = disabled, 1 = during an automatic Assist turn, 2 = also during playback.
constexpr bool valid(unsigned w,unsigned a,unsigned s,unsigned level=0,unsigned verify=0) { return w<=3 && a<=4 && s<=2 && level<=2 && verify<=1 && (!verify || (w && !a)); }
constexpr unsigned pack(unsigned w,unsigned a,unsigned s,unsigned level=0,unsigned verify=0) { return w|(a<<4)|(s<<8)|(level<<12)|(verify<<16); }
constexpr unsigned keyword(unsigned c) { return c&15; }
constexpr unsigned action(unsigned c) { return (c>>4)&15; }
constexpr unsigned stop(unsigned c) { return (c>>8)&15; }
constexpr unsigned level(unsigned c) { return (c>>12)&15; }
constexpr unsigned verify(unsigned c) { return (c>>16)&1; }
constexpr bool follow(unsigned c) { return c&(1u<<17); }
// One NVS write commits the word and the listener's choice together. Earlier
// firmware and remote settings have no local enable bit.
constexpr unsigned localEnable = 1u << 18;
// Inverted so records from B64 and earlier get the ready tone by default.
constexpr unsigned soundOff = 1u << 19;
constexpr bool sound(unsigned c) { return !(c & soundOff); }
constexpr unsigned setSound(unsigned c,bool on) { return on ? c & ~soundOff : c | soundOff; }
constexpr bool autoStart(unsigned c) { return keyword(c) && (c & localEnable); }
constexpr unsigned setAutoStart(unsigned c, bool enable) {
  return (c & ~localEnable) | (enable && keyword(c) ? localEnable : 0u);
}
constexpr bool trackPolarity(unsigned id) { return id==1 || id==3; }
// Five consecutive 30 ms inference steps. Stop is a local action only.
// Nabu uses a conservative threshold above the ESPHome Radio preset (217).
constexpr unsigned cutoff(unsigned id,unsigned level=0) {
  // Preserve B30 by default. Higher sensitivity lowers only the main threshold.
  if (id!=4 && level==1) return id==3?235:id==2?176:217;
  if (id!=4 && level==2) return id==3?212:id==2?153:176;
  return id==4 ? 128 : id==3 ? 247 : id==2 ? 190 : 232;
}
struct Scores {
  unsigned values[5]{},pos=0,total=0;
  bool push(unsigned v,unsigned cutoff) {
    total-=values[pos];
    total+=values[pos]=v;
    pos=(pos+1)%5;
    return total>=cutoff*5;
  }
};
// Local automatic capture only. A 10 ms block at 16 kHz. Keep the samples
// from before detection in the utterance, but never send a silent timeout.
struct Endpoint {
  enum Decision { More, Send, Drop };
  static constexpr unsigned guard=12, wait=360, limit=1200, hangover=135;
  unsigned frames=0, quiet=0, noise=0, recent=0;
  bool started=false;
  unsigned peak=0;
  // Retain a conservative speech level across a turn. Require four
  // adjacent frames so that a click cannot set the release threshold.
  unsigned history[3]{}, sustained=0, tailFrames=0, tailHot=0, tailRun=0;
  // One fixed gain for the entire buffered turn. Leave at least 6 dB
  // headroom when boosting and never attenuate a loud speaker.
  unsigned gain() const {
    if (!peak || peak>=16384) return 1;
    return peak<=2048 ? 8 : 16384/peak;
  }
  // Mark the interior of a long hesitation only after speech resumes.
  // Leave 220 ms at both edges. Align to full 20 ms transport packets.
  // Keep the original buffer intact for secure cleanup after the turn.
  struct Gap { unsigned first, next; };
  static constexpr unsigned minPause=70, edge=22;
  Gap gaps[limit/minPause]{};
  unsigned nGaps=0, cursor=0;
  unsigned resumeAt(unsigned sample) {
    if (cursor<nGaps && gaps[cursor].first==sample) return gaps[cursor++].next;
    return sample;
  }
  int32_t dc=0;
  Decision update(const int16_t* block,bool cueEcho=false) {
    if (++frames>=limit) return Drop;
    // Remove DC and low rumble for the detector only. The voice path keeps
    // the original PCM. Use a fixed-point 80 Hz high-pass at 16 kHz.
    unsigned sum=0;
    for (unsigned i=0;i<160;i++) {
      const int raw=block[i];
      const unsigned magnitude=unsigned(raw<0 ? -raw : raw);
      if (magnitude>peak) peak=magnitude;
      // When the ready tone dominates, average half a cycle apart to
      // cancel it but keep speech onset in the same 10 ms block.
      const int detector=cueEcho ? (raw+block[i<8 ? i+8 : i-8])/2 : raw;
      const int sample=detector-dc/32;
      dc+=sample;
      sum+=unsigned(sample<0 ? -sample : sample);
    }
    const unsigned level=sum/160;
    // Let playback decay. Estimate background from the quiet end of this
    // window. A speaker tail must not set the threshold for the whole turn.
    if (frames<=guard) {
      if (frames==6 || (frames>6 && level<noise)) noise=level;
      return More;
    }
    unsigned floor=level;
    for (const auto previous:history) if (previous<floor) floor=previous;
    history[frames%3]=level;
    if (floor>sustained) sustained=floor;
    if (!started) {
      // Follow a falling floor quickly, but do not learn a word as noise.
      if (level<noise) noise=(noise*3+level)/4;
      const unsigned onset=noise*2+10;
      recent=((recent<<1) | unsigned(level>=24 && level>=onset)) & 0x0fff;
      // Six active frames in 120 ms can be one short word. Isolated
      // clicks spread over the listening window cannot add up to a turn.
      if (__builtin_popcount(recent)>=6) {
        started=true;
        recent=0;
      } else if (frames>=wait) return Drop;
    } else {
      // A muted playback tail can put the initial noise estimate at zero.
      // Permit a residual floor 20 dB below a sustained syllable, bounded
      // at 64/32768. Leave the onset, quiet turns and hard timeout alone.
      const unsigned room=sustained>640 ? 64 : sustained/10;
      const unsigned sustain=(noise*2+6>room) ? noise*2+6 : room;
      // A few background bursts can repeatedly restart the ordinary
      // hangover. Also accept two seconds mostly 14 dB below a clear
      // syllable, never a steady input. Retain all the quiet audio.
      if (sustained>=240) {
        const unsigned tail=sustained>800 ? 160 : sustained/5;
        if (level>=tail) { ++tailRun; ++tailHot; } else tailRun=0;
        if (tailRun>=9 || tailHot>32) {
          tailFrames=tailHot=0;
        } else if (++tailFrames>=200 && !tailRun) return Send;
      }
      recent=((recent<<1) | unsigned(level>=16 && level>=sustain)) & 255;
      if (__builtin_popcount(recent)>=4) {
        if (quiet>=minPause && nGaps<limit/minPause) {
          const unsigned first=(frames-1-quiet+edge+1)/2;
          const unsigned next=(frames-1-edge)/2;
          gaps[nGaps++]={first*320,next*320};
        }
        quiet=0;
      } else if (++quiet>=hangover) return Send;
    }
    return More;
  }
};
}
