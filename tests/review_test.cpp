#include "review.hpp"
#include "offline.hpp"
#include <iostream>
#include <stdexcept>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
void wait(Review& r) {
 auto end=monotonic_ms()+10000;
 while(r.running() && monotonic_ms()<end) {r.tick();usleep(2000);}
 CHECK(!r.running());
}
int main(int argc,char** argv) {
 try {
  CHECK(argc==2);std::string exe=std::string(argv[1])+"/uci-review";
  Session s;s.moves={"e2e4"};s.terminal="resigned";
  Review r;Session live;live.mode="online";live.online_id="abcd1234";
  Session invalid;invalid.start_fen="invalid";CHECK(!r.open(invalid,exe) && !r.active());
  CHECK(!r.open(live,exe) && !r.active());CHECK(!r.open(Session(),exe));
  CHECK(r.open(s,exe));wait(r);CHECK(r.error.empty() && r.complete() && r.evaluated()==2);
  CHECK(r.evaluations()[0]->score.value==30 && r.evaluations()[1]->score.value==20);
  CHECK(r.quality(0)==Quality::Best);CHECK(s.moves.size()==1 && s.terminal=="resigned");
  auto key=r.key();s.moves={"d2d4"};CHECK(r.open(s,exe));CHECK(r.key()!=key && r.evaluated()==0);
  r.set_live_online(true);CHECK(!r.active() && !r.open(s,exe));
  for(int i=0;i<30;i++){r.tick();usleep(2000);}CHECK(r.reaped() && r.evaluated()==0);
  r.set_live_online(false);s.moves={"e2e4"};CHECK(r.open(s,exe));
  auto end=monotonic_ms()+4000;
  while(r.evaluated()==0 && monotonic_ms()<end){r.tick();usleep(2000);}CHECK(r.evaluated()>=1);
  r.cancel();auto count=r.evaluated();for(int i=0;i<20;i++){r.tick();usleep(2000);}CHECK(r.reaped() && r.evaluated()==count);
  CHECK(r.open(s,exe));wait(r);CHECK(r.complete());
  CHECK(r.open(s,std::string(argv[1])+"/uci-reviewfallback"));wait(r);CHECK(r.complete() && r.evaluations()[0]->score.value==30);
  // Different executable/budget identity never reuses the previous cache.
  CHECK(r.open(s,std::string(argv[1])+"/uci-reviewbad"));wait(r);CHECK(!r.error.empty() && !r.complete());
  CHECK(r.open(s,std::string(argv[1])+"/uci-reviewcrash"));wait(r);CHECK(!r.error.empty());
  CHECK(r.open(s,std::string(argv[1])+"/uci-reviewpartialcrash"));wait(r);
  CHECK(!r.error.empty() && r.evaluated()==1 && !r.quality(0));
  Review timeout(150);CHECK(timeout.open(s,std::string(argv[1])+"/uci-reviewtimeout"));wait(timeout);
  CHECK(!timeout.error.empty() && !timeout.active() && timeout.evaluated()==0);
  CHECK(r.open(s,"/no/stockfish"));wait(r);CHECK(!r.error.empty() && !r.active());
  // Both engine paths are cancelled and unavailable when human online starts.
  SessionStore store("/tmp/machess-review-boundary-"+std::to_string(getpid()));Offline game(store);
  Session bot;bot.mode="bot";bot.human_white=false;bot.engine.executable=std::string(argv[1])+"/uci-slow";
  CHECK(game.replace(bot));game.tick();CHECK(game.engine_active());
  r.set_live_online(false);CHECK(r.open(s,exe));CHECK(r.active());
  CHECK(game.replace(live));r.set_live_online(true);game.tick();r.tick();
  CHECK(!game.engine_active() && !r.active() && !r.open(s,exe));
  Uci direct;EngineSettings settings;settings.executable=exe;settings.level=8;direct.start(settings,10,true);
  end=monotonic_ms()+4000;while(!direct.ready() && direct.error.empty() && monotonic_ms()<end){direct.tick();usleep(2000);}CHECK(direct.ready());
  bool rejected=false;try{direct.analyse(live,0,10);}catch(...){rejected=true;}CHECK(rejected && !direct.searching());
  rejected=false;try{direct.search(live,10);}catch(...){rejected=true;}CHECK(rejected && !direct.searching());
  std::cout<<"review: real subprocess fixtures, partial resume, invalid/crashed/absent engine, stale generations, cache identity and both online engine gates OK\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
