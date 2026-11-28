#include "review.hpp"
#include <iostream>
#include <stdexcept>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
void analyse(Review& r,const Session& s) {
 CHECK(r.open(s));auto end=monotonic_ms()+45000;
 while(r.running() && monotonic_ms()<end){r.tick();usleep(2000);}
 if(!r.error.empty()) throw std::runtime_error(r.error+" after positions="+std::to_string(r.evaluated()));
 CHECK(r.complete() && !r.active());
 std::cout<<r.identity<<" positions="<<r.evaluated()<<"\n";
 for(size_t i=0;i<s.moves.size();i++) {
  CHECK(r.quality(i));std::cout<<i+1<<' '<<s.moves[i]<<' '<<quality_name(*r.quality(i))<<' '
      <<score_text(r.evaluations()[i]->score)<<" -> "<<score_text(r.evaluations()[i+1]->score)<<'\n';
 }
}
int main(int argc,char** argv) {
 try {
  Review r;Session s;s.start_fen="7k/8/5KQ1/8/8/8/8/8 w - - 0 1";s.terminal="finished";s.moves={"g6g7"};
  analyse(r,s);CHECK(r.evaluations()[0]->score.mate && r.evaluations()[0]->score.white_wins);
  CHECK(r.quality(0)==Quality::Mate);
  s.terminal="resigned";s.moves={"g6h7"};analyse(r,s);CHECK(r.quality(0)==Quality::Blunder);
  // Black's mating move must stay negative from White's perspective.
  s=Session();s.moves={"f2f3","e7e5","g2g4","d8h4"};s.terminal="finished";analyse(r,s);
  CHECK(r.evaluations()[3]->score.mate && !r.evaluations()[3]->score.white_wins && r.evaluations()[3]->score.value<0);
  CHECK(r.quality(3)==Quality::Mate && r.quality(2)==Quality::Blunder);
  if(argc==2) {
   SessionStore store(argv[1]);auto original=*store.load();auto game=original;
   if(game.moves.size()==38) {game.moves.push_back("d1d7");game.terminal="finished";}
   CHECK(game.moves.size()==39 && game.replay().outcome()=="Мат");analyse(r,game);
   CHECK(r.quality(38)==Quality::Mate && r.evaluations().back()->score.white_wins);
   CHECK(store.load()->moves==original.moves); // Analysis never rewrites saved truth.
  }
  std::cout<<"real Stockfish review: mate, missed mate/queen blunder, both colors and original save preservation OK\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
