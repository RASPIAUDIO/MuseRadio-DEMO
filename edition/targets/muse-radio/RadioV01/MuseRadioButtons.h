#pragma once
#include "MuseHAProto.h"
#include "MuseRadioTransport.h"

namespace MuseHA {
// ESPHome native API ListEntitiesButtonResponse / ButtonCommandRequest.
// Use separate idempotent buttons so automations never have to guess state.
constexpr uint32_t radioKey=0x28410300;
template<class Link> bool listRadioButtons(Link& link) {
  for (unsigned i=0;i<2;++i) {
    auto p=link.packet();
    p.text(1,i?"radio_resume":"radio_stop");
    p.key(2,radioKey+i);
    p.text(3,i?"Radio resume":"Radio stop");
    p.text(5,i?"mdi:play":"mdi:stop");
    if (!link.send(61,p)) return false;
  }
  return true;
}
inline void radioButton(Fields f) {
  using namespace MuseRadioTransport;
  uint32_t key=0;
  bool seen=false;
  while (f.next()) {
    if (f.field==1) {
      if (seen || f.wire!=5) return;
      seen=true;
      key=f.number;
    }
    if (f.field==2 && (f.wire!=0 || f.number)) return;
  }
  if (!f.valid) return;
  if (key==radioKey) state.request(Request::Stop);
  if (key==radioKey+1) state.request(Request::Resume);
}
}
