#include "offline.hpp"
#include <iostream>
#include <stdexcept>
#include <unistd.h>
#include <sys/stat.h>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main(int argc,char**argv) {
 try {
  CHECK(argc==2);std::string dir="/tmp/machess-offline-"+std::to_string(getpid());
  SessionStore store(dir); Offline game(store); Session s; s.mode="bot";s.engine.executable=std::string(argv[1])+"/uci-slow";s.human_white=false;
  game.replace(s);CHECK(!game.human_move("e2e4"));
  auto end=monotonic_ms()+4000;
  while(!game.engine_searching() && monotonic_ms()<end) {game.tick();usleep(2000);}CHECK(game.engine_searching());
  // Persisted bot-to-move contains no pending engine reply, and online cancels it.
  CHECK(store.load()->moves.empty() && !store.load()->human_white);
  Session online;online.mode="online";online.online_id="abcd1234";online.owner="owner";
  game.replace(online);
  for(int i=0;i<400;i++){game.tick();usleep(2000);}
  CHECK(game.record().mode=="online" && game.record().moves.empty() && !game.engine_active());
  CHECK(!game.human_move("e2e4"));
  Session finished=online;finished.moves={"e2e4"};finished.terminal="finished";
  CHECK(!game.complete_online(finished)); // No server status: no completion.
  finished.server_status="resign";finished.server_winner="black";
  auto other=finished;other.online_id="other123";CHECK(!game.complete_online(other));
  CHECK(game.complete_online(finished));CHECK(store.load()->server_winner=="black" && store.load()->moves==finished.moves);
  game.retry();game.tick();CHECK(!game.engine_active() && !game.can_human());
  // Resume bot side exactly once, using fresh process/generation.
  game.replace(s);end=monotonic_ms()+4000;
  while(game.record().moves.empty() && monotonic_ms()<end) {game.tick();usleep(2000);}CHECK(game.record().moves.size()==1);
  CHECK(store.load()->moves.size()==1 && game.board().at(square("e4"))=='P');
  CHECK(game.human_move("e7e5"));CHECK(store.load()->moves.size()==2);
  game.pause();
  Offline restored(store);CHECK(restored.record().moves.size()==2 && !restored.record().human_white);
  CHECK(restored.board().fen()==game.board().fen());
  // New games archive old records; terminal states never restart searches.
  Session terminal;terminal.mode="bot";terminal.terminal="resigned";terminal.engine=s.engine;
  restored.replace(terminal);for(int i=0;i<10;i++)restored.tick();CHECK(!restored.engine_active());CHECK(!restored.finish("resigned"));
  Session missing;missing.mode="bot";missing.human_white=false;missing.engine.executable="/no/engine";
  restored.replace(missing);restored.tick();CHECK(!restored.error.empty());CHECK(store.load()->mode=="bot");
  CHECK(restored.record().moves.empty());restored.to_local();CHECK(restored.record().mode=="local");
  CHECK(restored.human_move("e2e4"));
  chmod(dir.c_str(),0500);CHECK(!restored.human_move("e7e5"));CHECK(restored.record().moves.size()==1 && store.load()->moves.size()==1);
  CHECK(!restored.replace(Session()));CHECK(restored.record().moves.size()==1 && restored.can_human());
  chmod(dir.c_str(),0700);CHECK(restored.human_move("e7e5"));
  std::cout<<"offline: durable accepted moves, human side, bot first, restore thinking/reply, online isolation, terminal/missing engine, archive and write failure OK\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
