#include "../app/MnTracks.h"
#include <cassert>
#include <iostream>
#include <fstream>
#include <iterator>
int main(int argc,char** argv){
  assert(MnTracks::canFetch(30071,8192,1491168));
  assert(!MnTracks::canFetch(19000,8192,1491168));
  assert(!MnTracks::canFetch(30071,4095,1491168));
  assert(!MnTracks::canFetch(30071,8192,200000));
  const char* id=RadioFrance::identify("https://icecast.radiofrance.fr/fip-hifi.aac").id;
  assert(id && !strcmp(id,"7"));
  const char* body=R"({"stationId":7,
    "levels":[{"items":["a"],"position":0},{"items":["b"],"position":0},{"items":["c","d"],"position":0}],
    "steps":{"a":{"stepId":"a","title":"Main programme"},
     "b":{"stepId":"b","title":"Segment","fatherStepId":"a"},
     "c":{"embedType":"song","title":"Night Walk","authors":"Nova Quartet","fatherStepId":"b","start":100,"end":120},
     "d":{"title":"Future"}}})";
  MnTracks::Track first{},next{},invalid{};
  assert(MnTracks::parse(body,strlen(body),id,112,first));
  assert(!strcmp(first.song,"Night Walk") && !strcmp(first.performer,"Nova Quartet") && first.ttl==8);
  assert(MnTracks::parse(body,strlen(body),id,120,next));
  assert(!strcmp(next.song,"Segment") && !*next.performer);
  assert(!MnTracks::parse(body,strlen(body),"4",112,invalid));
  assert(!MnTracks::parse(body,strlen(body)/2,id,112,invalid));
  const char* lag=R"({"stationId":7,"levels":[{"items":["a","b","c"],"position":0}],
    "steps":{"a":{"embedType":"song","title":"Old","start":100,"end":120},
    "b":{"embedType":"song","title":"Current","authors":"Band","start":120,"end":180},
    "c":{"embedType":"song","title":"Future","start":179,"end":230}}})";
  MnTracks::Track successor{};
  // The next title is a forecast. FIP adjusted it by 162 seconds during
  // a live test. Never show it until the station advances its position.
  assert(!MnTracks::parse(lag,strlen(lag),id,156,invalid));
  std::string confirmed=lag;
  confirmed[confirmed.find("position\":0")+10]='1';
  assert(MnTracks::parse(confirmed.data(),confirmed.size(),id,156,successor));
  assert(!strcmp(successor.song,"Current") && !strcmp(successor.performer,"Band") && successor.ttl==24);
  assert(!MnTracks::parse(lag,strlen(lag),id,179,invalid));
  assert(!MnTracks::parse(lag,strlen(lag),id,230,invalid));
  const char* textId=R"({"stationId":"7","levels":[{"items":["x"],"position":0}],
    "steps":{"x":{"embedType":"song","title":"In Session","composers":"Nova"}}})";
  MnTracks::Track composition{};
  assert(MnTracks::parse(textId,strlen(textId),id,160,composition));
  assert(!strcmp(composition.song,"In Session") && !strcmp(composition.performer,"Nova"));
  std::string mismatch=body;
  const std::string parent=R"("fatherStepId":"b")";
  mismatch.replace(mismatch.find(parent),parent.size(),R"("fatherStepId":"z")");
  MnTracks::Track fallback{};
  assert(MnTracks::parse(mismatch.data(),mismatch.size(),id,112,fallback));
  assert(!strcmp(fallback.song,"Segment") && !*fallback.performer);
  if(argc==3) {
    std::ifstream in(argv[1]);
    std::string live(std::istreambuf_iterator<char>(in),{});
    MnTracks::Track t{};
    assert(MnTracks::parse(live.data(),live.size(),id,atoi(argv[2]),t));
    std::cout << t.performer << " / " << t.song << std::endl;
  }
  puts("PASS active track, nested programme, expiry, mismatched and partial metadata");
}
