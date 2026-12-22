// OTA also updates installations keeping their original LittleFS station files.
// Only complete factory URLs are matched. Preserve unrecognised query strings.
#pragma once
#include <string_view>

namespace RadioStationUpdates {
using View=std::string_view;
struct Update { View before, after; };
constexpr Update updates[] = {
  {"http://direct.franceculture.fr/live/franceculture-hifi.aac",
   "http://icecast.radiofrance.fr/franceculture-hifi.aac"},
  {"http://streaming.radio.rtl.fr/rtl-1-44-128?listen=webCwsBCggNCQgLDQUGBAcGBg",
   "https://icecast.rtl.fr/rtl-1-44-128"},
  {"http://ais-live.cloud-services.paris:8000/europe1.mp3",
   "https://europe1.lmn.fm/europe1.mp3"},
  {"http://cdn.nrjaudio.fm/audio1/fr/30401/aac_64.mp3?origine=fluxradios",
   "https://streaming.nrjaudio.fm/ou8o8xgk7oiu"},
  {"http://cdn.nrjaudio.fm/audio1/fr/30601/aac_64.mp3?origine=fluxradios",
   "https://streaming.nrjaudio.fm/oug7girb92oc"},
  {"http://cdn.nrjaudio.fm/audio1/fr/30201/aac_64.mp3?origine=fluxradios",
   "https://streaming.nrjaudio.fm/ou2n2epw5hs7"},
  {"http://cdn.nrjaudio.fm/audio1/fr/30001/aac_64.mp3?origine=fluxradios",
   "https://streaming.nrjaudio.fm/oumvmk8fnozc"},
  {"http://streaming.radio.rtl2.fr/rtl2-1-44-128",
   "https://icecast.rtl2.fr/rtl2-1-44-128"},
  {"http://streaming.radio.funradio.fr/fun-1-44-128",
   "https://icecast.funradio.fr/fun-1-44-128"},
  {"http://stream.live.vc.bbcmedia.co.uk/bbc_radio_fourfm",
   "http://as-hls-ww-live.akamaized.net/pool_55057080/live/ww/bbc_radio_fourfm/bbc_radio_fourfm.isml/bbc_radio_fourfm-audio%3d128000.norewind.m3u8"},
  {"http://stream.live.vc.bbcmedia.co.uk/bbc_6music",
   "http://as-hls-ww-live.akamaized.net/pool_81827798/live/ww/bbc_6music/bbc_6music.isml/bbc_6music-audio%3d128000.norewind.m3u8"},
  {"https://kexp-mp3-128.streamguys1.com/kexp128.mp3",
   "https://kexp.streamguys1.com/kexp160.aac"},
  {"https://kcrw.streamguys1.com/kcrw_192k_mp3_on_air",
   "https://streams.kcrw.com/kcrw_mp3"},
  {"http://direct.franceinter.fr/live/franceinter-hifi.aac",
   "http://icecast.radiofrance.fr/franceinter-hifi.aac"},
  {"http://direct.franceinfo.fr/live/franceinfo-hifi.aac",
   "http://icecast.radiofrance.fr/franceinfo-hifi.aac"},
  {"http://direct.franceinter.fr/live/francemusique-hifi.aac",
   "http://icecast.radiofrance.fr/francemusique-hifi.aac"},
  {"http://direct.fipradio.fr/live/fip-hifi.aac",
   "http://icecast.radiofrance.fr/fip-hifi.aac"},
  {"http://direct.fipradio.fr/live/fip-webradio2.mp3",
   "http://icecast.radiofrance.fr/fipjazz-midfi.mp3"},
  {"http://direct.fipradio.fr/live/fip-webradio3.mp3",
   "http://icecast.radiofrance.fr/fipgroove-midfi.mp3"},
  {"http://direct.fipradio.fr/live/fip-webradio1.mp3",
   "http://icecast.radiofrance.fr/fiprock-midfi.mp3"},
  {"http://direct.mouv.fr/live/mouv-midfi.mp3",
   "http://icecast.radiofrance.fr/mouv-midfi.mp3"},
  {"http://icecast.radiofrance.fr/franceculture-hifi.aac?id=openapi",
   "http://icecast.radiofrance.fr/franceculture-hifi.aac"},
  {"https://stream.radiofrance.fr/franceculture/franceculture_hifi.m3u8",
   "http://icecast.radiofrance.fr/franceculture-hifi.aac"},
  {"http://live02.rfi.fr/rfimonde-96k.mp3",
   "http://rfimonde-96k.ice.infomaniak.ch/rfimonde-96k.mp3"},
  {"https://streaming.nrjaudio.fm/ou8o8xgk7oiu?origine=fluxradios",
   "https://streaming.nrjaudio.fm/ou8o8xgk7oiu"},
  {"https://streaming.nrjaudio.fm/oug7girb92oc?origine=tingfm",
   "https://streaming.nrjaudio.fm/oug7girb92oc"},
  {"http://icecast.rtl.fr/rtl-1-44-128",
   "https://icecast.rtl.fr/rtl-1-44-128"},
  {"http://icecast.rtl2.fr/rtl2-1-44-128",
   "https://icecast.rtl2.fr/rtl2-1-44-128"},
  {"http://icecast.funradio.fr/fun-1-44-128",
   "https://icecast.funradio.fr/fun-1-44-128"},
  {"http://radios.rtbf.be/laprem1ere-128.mp3",
   "https://radio.rtbf.be/lapremiere/mp3-160/rv"},
  {"http://radios.rtbf.be/classic21-128.mp3",
   "https://radio.rtbf.be/c21/mp3-160/rv"},
  {"http://radios.rtbf.be/musiq3-128.mp3",
   "https://radio.rtbf.be/musiq3/mp3-320/rv"},
};

inline View takeLine(View& file) {
  size_t end=file.find('\n');
  auto line=file.substr(0,end);
  file.remove_prefix(end==View::npos ? file.size() : end+1);
  if (!line.empty() && line.back()=='\r') line.remove_suffix(1);
  return line;
}

// Return 0 when no write is needed, -1 on allocation failure. Only stream
// changed spans to the output, so a normal reboot allocates no output buffer.
template<typename Append>
int rewrite(View file,bool catalogue,View names,Append append) {
  View remaining=file;
  size_t copied=0, slot=0;
  int changes=0;
  while (!remaining.empty()) {
    auto line=takeLine(remaining);
    auto name=takeLine(names);
    ++slot;
    if (catalogue) {
      auto pos=line.rfind('|');
      if (pos==View::npos) continue;
      line.remove_prefix(pos+1);
    }
    View replacement;
    if (!catalogue && slot==16 && name=="RTBF" &&
        line=="http://broadcast.infomaniak.ch/belrtl-mp3-128.mp3")
      replacement="https://radio.rtbf.be/lapremiere/mp3-160/rv";
    else for (const auto& mapping:updates)
      if (line==mapping.before) { replacement=mapping.after; break; }
    if (replacement.empty()) continue;
    size_t start=size_t(line.data()-file.data());
    if ((start>copied && !append(file.substr(copied,start-copied))) || !append(replacement)) return -1;
    copied=start+line.size();
    ++changes;
  }
  if (changes && copied<file.size() && !append(file.substr(copied))) return -1;
  return changes;
}
}
