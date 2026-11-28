#include "evaluation.hpp"
#include <iostream>
#include <cmath>
#include <stdexcept>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main() {
 try {
  CHECK(expectation(Score{},true)==.5);
  CHECK(std::abs(expectation({false,300,false},true)-1./(1.+std::exp(-1.)))<1e-12);
  CHECK(std::abs(move_accuracy(Score{},Score{false,-300,false},true)-
        100*(1.-(.5-1./(1.+std::exp(1.)))))<1e-10);
  CHECK(move_accuracy(Score{},Score{false,-300,false},true)==
        move_accuracy(Score{},Score{false,300,false},false));
  CHECK(expectation({false,100000,false},true)>.999);
  CHECK(expectation({false,-100000,false},true)<.001);
  CHECK(expectation({true,0,true},true)==1 && expectation({true,0,false},true)==0);
  CHECK(expectation({true,-4,false},false)==1);
  CHECK(!bar_white_fraction({}));
  CHECK(*bar_white_fraction(Score{})==.5);
  CHECK(*bar_white_fraction(Score{false,300,false})>.5);
  CHECK(bar_white_at_top(true) && !bar_white_at_top(false));
  CHECK(move_accuracy(Score{},Score{},true)==100);
  CHECK(move_accuracy(Score{},Score{false,100,false},true)==100);
  CHECK(move_accuracy(Score{},Score{false,-100,false},true)>
        move_accuracy(Score{},Score{false,-600,false},true));
  CHECK(move_accuracy({true,0,true},{true,0,false},true)==0);
  CHECK(move_accuracy({true,0,false},{true,0,false},false)==100);
  for(bool flip:{false,true}) for(double cell:{32.,40.,50.}) for(int sq:{0,7,56,63,27}) {
    auto badge=review_badge(sq,flip,200,20,cell,Quality::Good);
    CHECK(badge && badge->x>=200 && badge->y>=20);
    CHECK(badge->x+badge->size<=200+8*cell && badge->y+badge->size<=20+8*cell);
    CHECK(badge->x>200+(flip?7-sq%8:sq%8)*cell+cell*.5);
    CHECK(badge->y<20+(flip?sq/8:7-sq/8)*cell+cell*.1);
  }
  CHECK(!review_badge(-1,false,200,20,50,Quality::Good));
  CHECK(!review_badge(0,false,200,20,50,{}));
  auto w=*parse_info("info depth 12 multipv 1 score cp 125 nodes 30 pv e2e4 e7e5",true);
  auto b=*parse_info("info depth 12 score cp 125 pv e7e5",false);
  CHECK(w.score.value==125 && b.score.value==-125 && !w.score.mate && w.depth==12);
  auto m=*parse_info("info depth 16 score mate -3 pv a1a2",false);
  CHECK(m.score.mate && m.score.value==3 && m.score.white_wins && score_text(m.score)=="#3");
  CHECK(parse_info("info depth 8 score mate 3 pv a1a2",false)->score.value==-3);
  CHECK(!parse_info("info depth 8 score mate 0 pv a1a2",true)->score.white_wins);
  CHECK(parse_info("info depth 8 score mate 0 pv a1a2",false)->score.white_wins);
  for(auto s:{"info depth 9 score cp 60 lowerbound pv e2e4","info depth 9 score cp 60 upperbound pv e2e4",
      "info depth 9 multipv 2 score cp 60 pv e2e4", "info depth 9 score cp 60", "info depth 9 score mate 999999999999 pv e2e4",
      "info string score cp 1 pv e2e4", "info depth 0 score cp 0 pv e2e4", "info depth 8 score cp 3x pv e2e4"}) CHECK(!parse_info(s,true));
  Evaluation before{{false,50,false},12,{"e2e4"}},after{{false,45,false},12,{"e7e5"}};
  CHECK(classify(before,after,true,"e2e4",false,false)==Quality::Best);
  CHECK(classify(before,after,true,"d2d4",false,false)==Quality::Good);
  after.score.value=-600;CHECK(classify(before,after,true,"d2d4",false,false)==Quality::Blunder);
  before.score.value=-50;before.pv={"e7e5"};after.score.value=600;
  CHECK(classify(before,after,false,"d7d5",false,false)==Quality::Blunder);
  before.score={false,0,false};before.pv={"e2e4"};after.score={false,-100,false};
  CHECK(classify(before,after,true,"d2d4",false,false)==Quality::Inaccuracy);
  after.score.value=-200;CHECK(classify(before,after,true,"d2d4",false,false)==Quality::Mistake);
  before.score={true,3,true};after.score={false,1500,false};before.pv={"e2e4"};
  CHECK(classify(before,after,true,"e2e4",false,false)!=Quality::Best); // missed forced mate
  after.score={true,-2,false};CHECK(classify(before,after,true,"e2e4",false,false)==Quality::Blunder);
  before.score={true,-4,false};after.score={true,-3,false};CHECK(classify(before,after,true,"e2e4",true,false)==Quality::Forced);
  CHECK(classify(before,after,false,"e7e5",false,true)==Quality::Mate);
  auto mate=Board::from_fen("7k/6Q1/6K1/8/8/8/8/8 b - - 0 1");
  auto exact=*terminal_evaluation(mate);CHECK(exact.score.mate && exact.score.white_wins && exact.score.value==0);
  CHECK(score_text(exact.score)=="#0");
  CHECK(terminal_evaluation(Board::from_fen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"))->score.value==0);
  auto draw=*terminal_evaluation(Board::from_fen("7k/5Q2/6K1/8/8/8/8/8 b - - 0 1"));
  CHECK(expectation(draw.score,true)==.5 && move_accuracy(Score{},draw.score,false)==100);
  CHECK(!terminal_evaluation(Board()));
  std::cout<<"evaluation: exact UCI info, white normalization, signed mates, quality loss and terminal scores OK\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
