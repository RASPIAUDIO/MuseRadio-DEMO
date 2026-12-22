// From edition: g++ -std=c++17 -I targets/muse-radio/RadioV01 -I targets/muse-radio/libraries/ArduinoJson/src recovery/lab/radio_france_test.cpp -o /tmp/rf && /tmp/rf
#include "RadioFrance.h"
#include <cassert>
#include <cstdio>

int main() {
  using namespace RadioFrance;
  struct Mapping { const char* url; const char* id; };
  for (auto e : {
    Mapping{"http://direct.fipradio.fr/live/fip-hifi.aac","7"},
    Mapping{"https://icecast.radiofrance.fr/fip.mp3?id=openapi","7"},
    Mapping{"http://direct.franceinter.fr/live/francemusique-hifi.aac","4"},
    Mapping{"https://icecast.radiofrance.fr/francemusique-midfi.mp3","4"},
    Mapping{"http://direct.fipradio.fr/live/fip-webradio1.mp3","64"},
    Mapping{"http://direct.fipradio.fr/live/fip-webradio2.mp3","65"},
    Mapping{"http://direct.fipradio.fr/live/fip-webradio3.mp3","66"},
    Mapping{"https://icecast.radiofrance.fr/fipjazz-midfi.mp3?x=3","65"},
    Mapping{"https://icecast.radiofrance.fr/francemusiquebaroque-hifi.aac","408"},
  }) {
    auto st=identify(e.url);
    assert(st.id && st.badge && View(st.id)==e.id);
  }
  for (auto link : {"https://icecast.radiofrance.fr.example.org/fip.mp3",
                    "https://icecast.radiofrance.fr@other.test/fip.mp3",
                    "https://icecast.radiofrance.fr/franceculture-hifi.aac",
                    "https://icecast.radiofrance.fr/fipfake-hifi.aac",
                    "https://icecast.radiofrance.fr/a?url=/fip-hifi.aac",
                    "file:///fip.mp3",""}) assert(!identify(link).badge);
  auto unsupported=identify("https://icecast.radiofrance.fr/fippop-hifi.aac");
  assert(!unsupported.id && View(unsupported.badge)=="FIP");

  ArduinoJson::JsonDocument d;
  auto err=ArduinoJson::deserializeJson(d,R"({
    "stationId":4,
    "levels":[{"items":["show"],"position":0},{"items":["old","playing","next"],"position":1}],
    "steps":{
      "show":{"stepId":"show","title":"Concert","titleConcept":"Presenter","embedType":"expression",
              "visual":"11111111-2222-3333-4444-555555555555","start":50,"end":500},
      "old":{"title":"Before","embedType":"song","end":99},
      "playing":{"title":"Music","authors":"Artist","embedType":"song","fatherStepId":"show",
                 "visual":"https://www.radiofrance.fr/s3/400x400_track.jpg","start":100,"end":130},
      "next":{"title":"Tomorrow","embedType":"song","start":501}
    }})");
  assert(!err);
  auto pick=[&](int64_t now){return RadioFrance::select(d.as<ArduinoJson::JsonObjectConst>(),"4",now);};
  auto t=pick(105);
  assert(View(t.title)=="Music" && View(t.artist)=="Artist" && t.ttl==25);
  assert(View(t.image)=="https://www.radiofrance.fr/s3/400x400_track.jpg" && uuid(t.programme));
  assert(View(pick(130).title)=="Concert" && uuid(pick(130).image) && pick(130).ttl==60);
  assert(!*pick(501).title && !*pick(49).title);
  assert(!*RadioFrance::select(d.as<ArduinoJson::JsonObjectConst>(),"7",105).title);
  auto playing=d["steps"]["playing"].as<ArduinoJson::JsonObject>();
  for (auto url : {"","https://www.radiofrance.fr.evil/s3/image","https://www.radiofrance.fr/s3/../path",
                   "https://www.radiofrance.fr/s3/bad\r\nX","http://other/cover.jpg",
                   "11111111-2222-3333-4444-55555555555t"}) {
    playing["visual"]=url;
    auto s=pick(110);
    assert(!*s.image && uuid(s.programme) && View(s.title)=="Music");
  }
  playing["coverUuid"]="11111111-2222-3333-4444-555555555556";
  assert(uuid(pick(110).image));
  playing["fatherStepId"]="another";
  assert(View(pick(110).title)=="Concert");
  playing.remove("fatherStepId");
  for(int n:{0,2,-1,999}) {
    d["levels"][1]["position"]=n;
    assert(View(pick(110).title)=="Concert");
  }
  d["levels"][0]["position"]=nullptr;
  assert(!*pick(110).title);
  d["stationId"]="7";
  d["levels"][1]["position"]=1;
  playing.remove("coverUuid");
  auto missing=RadioFrance::select(d.as<ArduinoJson::JsonObjectConst>(),"7",105);
  assert(View(missing.title)=="Music" && !*missing.image && !*missing.programme);
  puts("PASS Radio France stations, selection, timing, visual validation and fallback");
}
