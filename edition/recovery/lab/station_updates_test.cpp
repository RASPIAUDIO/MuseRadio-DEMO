// From edition: g++ -std=c++17 -I targets/muse-radio/RadioV01 recovery/lab/station_updates_test.cpp -o /tmp/stations && /tmp/stations
#include "RadioStationUpdates.h"
#include <cassert>
#include <cstdio>
#include <string>

int main() {
  using namespace RadioStationUpdates;
  std::string result;
  auto save=[&](View span){ result.append(span); return true; };
  for (auto item:updates) {
    std::string original(item.before), expected(item.after);
    std::string custom=original+"?custom=1";
    assert(original!=expected && expected.size()<192);
    for (auto& entry:updates) assert(entry.before!=item.after);
    const std::string prefix="My station|Custom|ZZ|";
    const std::string catalog=prefix+original+"\r\n"+prefix+custom+"\n"+original;
    result.clear();
    assert(rewrite(catalog,true,"",save)==1);
    assert(result==prefix+expected+"\r\n"+prefix+custom+"\n"+original);
    result.clear();
    assert(rewrite(original+"\n\n"+custom+"\r\n"+original,false,"",save)==2);
    assert(result==expected+"\n\n"+custom+"\r\n"+expected);
    assert(rewrite(result,false,"",[](View){assert(false);return false;})==0);
    assert(rewrite(original,false,"",[](View){return false;})==-1);
  }
  std::string bel="http://broadcast.infomaniak.ch/belrtl-mp3-128.mp3";
  std::string empty(15,'\n');
  result.clear();
  assert(rewrite(empty+bel,false,empty+"RTBF\r\n",save)==1);
  assert(result==empty+"https://radio.rtbf.be/lapremiere/mp3-160/rv");
  assert(rewrite(empty+bel,false,empty+"Bel RTL\n",save)==0);
  assert(rewrite(bel,false,"RTBF\n",save)==0);
  assert(rewrite(empty+bel+"?keep",false,empty+"RTBF\n",save)==0);
  assert(rewrite("custom|Talk|BE|"+bel,true,"",save)==0);
  puts("PASS factory migration, custom queries, blank slots, CRLF, RTBF, failed writes and idempotence");
}
