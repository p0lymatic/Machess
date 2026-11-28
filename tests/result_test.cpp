#include "result.hpp"
#include <iostream>
#include <stdexcept>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main() {
 try {
  Session s; CHECK(!result(s));
  s.moves={"f2f3","e7e5","g2g4","d8h4"};s.terminal="finished";
  auto r=*result(s);CHECK(r.title=="Чёрные победили" && r.score=="0–1" && r.mate && r.reason=="Мат");
  s.mode="bot";s.human_white=true;CHECK(result(s)->title=="Поражение");
  s.human_white=false;CHECK(result(s)->title=="Победа");
  s=Session();s.mode="bot";s.human_white=false;s.terminal="resigned";
  CHECK(result(s)->winner_white==true && result(s)->title=="Поражение");
  s=Session();s.start_fen="7k/5Q2/6K1/8/8/8/8/8 b - - 0 1";s.terminal="finished";
  CHECK(result(s)->score=="½–½" && result(s)->reason=="Пат" && !result(s)->winner_white);
  Game g;g.id="abcd1234";g.board=s.replay();g.loaded=true;g.status="started";
  CHECK(!result(g, true));g.loaded=false;g.status="mate";g.winner="black";CHECK(!result(g,true));
  g.loaded=true;g.status="unknown";CHECK(!result(g,true));g.status="mate";
  CHECK(result(g,true)->title=="Поражение" && result(g,true)->score=="0–1");
  g.winner="";CHECK(!result(g,true));g.status="stalemate";CHECK(result(g,true)->score=="½–½");
  g.status="unknownFinish";g.winner="";CHECK(result(g,true)->score=="*" && result(g,true)->title=="Партия завершена");
  g.status="resign";g.winner="white";CHECK(result(g,true)->title=="Победа");
  Game streamed;
  streamed.reconcile(R"({"type":"gameFull","id":"abc12345","variant":{"key":"standard"},"state":{"moves":"f2f3 e7e5 g2g4 d8h4","status":"started"}})",100);
  CHECK(streamed.board.outcome()=="Мат" && !result(streamed,true));
  streamed.reconcile(R"({"type":"gameState","moves":"f2f3 e7e5 g2g4 d8h4","status":"mate","winner":"black"})",200);
  CHECK(result(streamed,true)->title=="Поражение");
  // Disconnect metadata and an unconfirmed board mate never authorize review.
  s=Session();s.mode="online";s.online_id=g.id;CHECK(!result(s));
  s.server_status="started";s.terminal="finished";CHECK(!result(s));
  s.server_status="resign";s.server_winner="black";CHECK(result(s)->score=="0–1");
  std::cout<<"result: identities, mate, stalemate, resign and confirmed server gate OK\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
