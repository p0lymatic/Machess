#include "evaluation.hpp"
#include <iostream>
#include <stdexcept>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main() {
 try {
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
  CHECK(!terminal_evaluation(Board()));
  std::cout<<"evaluation: exact UCI info, white normalization, signed mates, quality loss and terminal scores OK\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
