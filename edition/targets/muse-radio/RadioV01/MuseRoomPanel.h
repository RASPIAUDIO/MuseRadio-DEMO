#pragma once
#include "ListView.h"
#include "MuseCalibration.h"
#include <cstdio>

namespace MuseRoom {
enum class Request { None, Start, Cancel, Compare, Save, Clear };
struct Panel {
  bool open=false,after=false;
  int option=0;
  Report report{};
  Trim kept{};
  Request request=Request::None;
  void enter(Trim saved) {
    *this=Panel{};
    open=true;
    kept=saved;
  }
  void update(Report next) {
    if(next.state!=report.state) {option=0;after=false;}
    report=next;
  }
  Request key(ListKey k) {
    request=Request::None;
    const auto state=report.state;
    const int last=state==Status::Idle ? (kept.on()?2:1) : state==Status::Ready ? 2 : 0;
    if(k==ListKey::Down && option<last) ++option;
    if(k==ListKey::Up && option) --option;
    if(k==ListKey::Home || k==ListKey::Back || (k==ListKey::Select && option==last)) {
      if(k==ListKey::Home || state==Status::Idle) open=false;
      update({});
      return request=Request::Cancel;
    }
    if(k!=ListKey::Select) return request;
    if(state==Status::Idle) return request=option ? Request::Clear : Request::Start;
    if(state==Status::Ready && !option) {after=!after;return request=Request::Compare;}
    return request=Request::Save;
  }
  void draw(ListView& out) const {
    snprintf(out.title,sizeof out.title,"Acoustic calibration");
    auto row=[&](const char* title,const char* value="") {
      auto& line=out.row[out.rows++];
      snprintf(line.name,sizeof line.name,"%s",title);
      snprintf(line.value,sizeof line.value,"%s",value);
    };
    auto cuts=[&](Trim v) {
      char str[24];
      snprintf(str,sizeof str,"%d dB",-int(v.low));row("250 Hz",str);
      snprintf(str,sizeof str,"%d dB",-int(v.mid));row("500 Hz",str);
    };
    const char* error=nullptr;
    switch(report.state) {
      case Status::Idle:
        row("Both mics required");
        if(!kept.on()) row("Speaker only. Keep quiet.");
        row("Local test tones","6.4 s");
        if(kept.on()) cuts(kept);
        out.selected=out.rows+option;
        row("Start test");
        if(kept.on()) row("Remove correction");
        row("Back");
        break;
      case Status::Running:
        snprintf(out.position,sizeof out.position,"%u%%",unsigned(report.progress));
        row("Measuring both mics");
        row("Keep the room quiet");
        row("Audio stays on this radio");
        out.selected=out.rows;
        row("Cancel");
        break;
      case Status::Ready:
        row("Suggested cuts");
        cuts(report.proposed);
        out.selected=out.rows+option;
        row("Compare",after?"After":"Before");
        row("Apply and save");
        row("Discard");
        break;
      case Status::Neutral: error="No excess detected";break;
      case Status::Signal: error="Check both mics and noise";break;
      case Status::Unstable: error="Readings disagree";break;
      case Status::Busy: error="Close mic or voice apps";break;
      case Status::Jack: error="Unplug headphones";break;
      case Status::Bypass: error="Select a sound profile";break;
      case Status::Level: error="Keep volume at 20 to 45";break;
      case Status::Clock: error="Use 44.1 or 48 kHz audio";break;
      case Status::Memory: error="Not enough memory";break;
      case Status::SaveError: error="Could not save";break;
    }
    if(error) {
      row(error);
      row("Settings unchanged");
      out.selected=out.rows;
      row("Back");
    }
    // listSize is reserved for scrolling views. A short list would draw
    // a scrollbar taller than the LCD.
    out.listSize=0;
    if(report.state==Status::Idle && kept.on()) snprintf(out.position,sizeof out.position,"On");
  }
};
}
