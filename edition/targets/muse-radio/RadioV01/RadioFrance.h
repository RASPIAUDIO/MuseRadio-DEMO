// Direct radio only. Keep the metadata policy independent of HTTP and the display.
#pragma once
#ifndef RADIOFRANCE_MOUNTS_ONLY
#include <ArduinoJson.h>
#endif
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <string_view>

namespace RadioFrance {
using View = std::string_view;
struct Station {
  const char* id = nullptr;
  const char* badge = nullptr;
};

inline Station identify(View url) {
  const auto scheme = url.find("://");
  if (scheme == View::npos || (url.substr(0,scheme)!="https" && url.substr(0,scheme)!="http")) return {};
  url.remove_prefix(scheme+3);
  auto slash=url.find('/');
  if (slash==View::npos) return {};
  auto host=url.substr(0,slash);
  if (host!="icecast.radiofrance.fr" && host!="direct.fipradio.fr" &&
      host!="direct.franceinter.fr" && host!="direct.francemusique.fr") return {};
  url.remove_prefix(slash+1);
  url=url.substr(0,url.find_first_of("?#"));
  if (url.substr(0,5)=="live/") url.remove_prefix(5);
  auto dot=url.rfind('.');
  if (dot==View::npos || (url.substr(dot)!=".aac" && url.substr(dot)!=".mp3")) return {};
  url=url.substr(0,dot);
  auto dash=url.rfind('-');
  if (dash!=View::npos && (url.substr(dash)=="-hifi" || url.substr(dash)=="-midfi" || url.substr(dash)=="-lofi"))
    url=url.substr(0,dash);

  // The original presets use direct.fipradio.fr names, not Icecast mount names.
  // Some recent streams have audio but no pull feed. Keep native ICY on those.
  static constexpr struct { const char* mount; const char* id; } stations[] = {
    {"fip","7"}, {"fiprock","64"}, {"fipjazz","65"}, {"fipgroove","66"},
    {"fip-webradio1","64"}, {"fip-webradio2","65"}, {"fip-webradio3","66"},
    {"fipworld","69"}, {"fipnouveautes","70"}, {"fipreggae","71"}, {"fipelectro","74"},
    {"fipmetal","77"}, {"fiphiphop",nullptr}, {"fippop",nullptr}, {"fiplatines",nullptr},
    {"fipcultes",nullptr}, {"fipsacrefrancais",nullptr},
    {"francemusique","4"}, {"francemusiqueeasyclassique","401"}, {"francemusiqueclassiqueplus","402"},
    {"francemusiqueconcertsradiofrance","403"}, {"francemusiqueocoramonde","404"},
    {"francemusiquelajazz","405"}, {"francemusiquelacontemporaine","406"},
    {"francemusiquelabo","407"}, {"francemusiquebaroque","408"}, {"francemusiqueopera","409"},
    {"francemusiquepianozen",nullptr}, {"francemusiqueclassiquelove",nullptr}
  };
  for (const auto& entry : stations)
    if (url==entry.mount) return {entry.id, url.substr(0,3)=="fip" ? "FIP" : "France Musique"};
  return {};
}

#ifndef RADIOFRANCE_MOUNTS_ONLY
inline bool uuid(View id) {
  if (id.size()!=36) return false;
  for (unsigned i=0;i<36;++i) {
    char c=id[i];
    if (i==8 || i==13 || i==18 || i==23) {
      if (c!='-') return false;
    } else if (!(('0'<=c && c<='9') || ('a'<=c && c<='f') || ('A'<=c && c<='F'))) return false;
  }
  return true;
}

inline const char* visual(ArduinoJson::JsonObjectConst item) {
  const char* src=item["visual"] | "";
  View v(src);
  constexpr View base="https://www.radiofrance.fr/s3/";
  if (uuid(v)) return src;
  if (v.size()>base.size() && v.size()<=768 && v.substr(0,base.size())==base &&
      v.find_first_of("@\\?#")==View::npos && v.find("/../")==View::npos) {
    for (unsigned char c:v) if (c<=32 || c==127) return "";
    return src;
  }
  const char* cover=item["coverUuid"] | "";
  return uuid(cover) ? cover : "";
}

// All pointers are borrowed from the JSON document until the worker copies them.
struct Selection {
  const char* title="";
  const char* artist="";
  const char* image="";
  const char* programme="";
  uint32_t ttl=60;
};

inline Selection select(ArduinoJson::JsonObjectConst root, const char* station, int64_t now) {
  using namespace ArduinoJson;
  const auto id=root["stationId"];
  if (!station || (id.is<int>() ? id.as<int>()!=std::atoi(station) : View(id | "")!=station)) return {};
  JsonObjectConst programme, song;
  auto steps=root["steps"].as<JsonObjectConst>();
  for (JsonObjectConst level : root["levels"].as<JsonArrayConst>()) {
    // Neighbours may be yesterday's show or tomorrow's playlist.
    int pos=level["position"] | -1;
    auto items=level["items"].as<JsonArrayConst>();
    if (pos<0 || size_t(pos)>=items.size()) continue;
    const char* key=items[pos] | "";
    auto item=steps[key].as<JsonObjectConst>();
    if (!*key || !*(item["title"] | "") || (item["start"] | int64_t(0))>now ||
        (!item["end"].isNull() && (item["end"] | int64_t(0))<=now)) continue;
    if (View(item["embedType"] | "")=="song") song=item;
    else if (!programme) programme=item;
  }
  if (song && programme && song["fatherStepId"].is<const char*>() &&
      View(song["fatherStepId"].as<const char*>())!=(programme["stepId"] | "")) song=JsonObjectConst{};
  auto item=song?song:programme;
  if (!item) return {};
  Selection s;
  s.title=item["title"] | "";
  s.artist=item["authors"] | "";
  if (!*s.artist) s.artist=song ? (item["composers"] | "") : (item["titleConcept"] | "");
  if (!strcmp(s.title,s.artist)) s.artist="";
  s.image=visual(item);
  if (song && programme) s.programme=visual(programme);
  if (!strcmp(s.image,s.programme)) s.programme="";
  auto end=item["end"] | int64_t(0);
  if (end>now && end-now<s.ttl) s.ttl=uint32_t(end-now);
  return s;
}
#endif
}
