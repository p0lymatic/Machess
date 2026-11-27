#include "offline.hpp"
#include <iostream>
#include <stdexcept>
#include <sys/resource.h>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
void reply(Offline& game) {
 size_t before=game.record().moves.size();auto deadline=monotonic_ms()+14000;
 while(game.record().moves.size()==before && game.error.empty() && monotonic_ms()<deadline) {game.tick();usleep(2000);}
 if(!game.error.empty())throw std::runtime_error(game.error);
 CHECK(game.record().moves.size()==before+1);
}
int main() {
 try {
  CHECK(!Uci::discover().empty());
  std::string dir="/tmp/machess-real-engine-"+std::to_string(getpid());
  // All eight levels, both sides, several legal moves and restoration of pending work.
  for(int level=1;level<=8;level++) for(bool white:{true,false}) {
    Session s;s.mode="bot";s.human_white=white;s.engine.level=level;
    {
      SessionStore store(dir);Offline game(store);CHECK(game.replace(s));
      if(!white) reply(game);
      for(int i=0;i<2;i++) {
        CHECK(game.can_human());auto m=game.board().legal().front();CHECK(game.human_move(m.uci()));
        CHECK(store.load()->moves==game.record().moves);
        reply(game);CHECK(store.load()->moves==game.record().moves);
      }
      CHECK(game.record().engine.identity.find("Stockfish")!=std::string::npos);
      // Save immediately after a human move; the next launch must compute a new reply.
      CHECK(game.human_move(game.board().legal().front().uci()));
    }
    {
      SessionStore store(dir);Offline game(store);auto before=game.record().moves.size();reply(game);
      CHECK(game.record().moves.size()==before+1 && game.board().white()==white);
      CHECK(game.record().engine.level==level);
      std::cout<<game.record().engine.identity<<" level="<<level<<" human="<<(white?"white":"black")<<" plies="<<game.record().moves.size()<<" restored OK\n";
      Session online;online.mode="online";online.online_id="abcd1234";online.owner="fixture";
      CHECK(game.replace(online));for(int i=0;i<20;i++){game.tick();usleep(1000);}CHECK(!game.engine_active() && game.record().moves.empty());
    }
  }
  struct rusage usage{};getrusage(RUSAGE_CHILDREN,&usage);
  std::cout<<"real Stockfish OK; child ru_maxrss="<<usage.ru_maxrss<<" KiB (desktop engine, includes NNUE; Hash is not total RAM)\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
