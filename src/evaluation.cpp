#include "evaluation.hpp"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <iomanip>
#include <sstream>
namespace machess {
namespace {
bool number(const std::string& s,int& n,int limit) {
    auto r=std::from_chars(s.data(),s.data()+s.size(),n);
    return r.ec==std::errc{} && r.ptr==s.data()+s.size() && n>=-limit && n<=limit;
}
bool move_text(const std::string& s) {
    return (s.size()==4 || (s.size()==5 && std::string("qrbn").find(s[4])!=std::string::npos)) &&
        s[0]>='a' && s[0]<='h' && s[1]>='1' && s[1]<='8' && s[2]>='a' && s[2]<='h' && s[3]>='1' && s[3]<='8';
}
}
double expectation(const Score& s,bool white) {
    if(s.mate) return s.white_wins==white?1.:0.;
    return 1./(1.+std::exp(-std::clamp((white?double(s.value):-double(s.value))/300.,-100.,100.)));
}
double move_accuracy(const Score& before,const Score& after,bool white) {
    return 100.*(1.-std::max(0.,expectation(before,white)-expectation(after,white)));
}
std::optional<double> bar_white_fraction(const std::optional<Score>& score) {
    if(!score) return {};
    return expectation(*score,true);
}
bool bar_white_at_top(bool flipped) { return flipped; }
std::optional<BadgeGeometry> review_badge(int sq,bool flip,double x,double y,double cell,std::optional<Quality> q) {
    if(!q || sq<0 || sq>=64 || cell<=0) return {};
    double size=cell*.36, inset=cell*.025;
    return BadgeGeometry{x+(flip?7-sq%8:sq%8)*cell+cell-size-inset,
        y+(flip?sq/8:7-sq/8)*cell+inset,size};
}
std::optional<Evaluation> parse_info(const std::string& line,bool white) {
    if(line.size()>32768) return {};
    std::istringstream in(line);std::string t,value,kind;in>>t;if(t!="info") return {};
    Evaluation e;bool depth=false,score=false,multipv=false;
    while(in>>t) {
        if(t=="string" || t=="lowerbound" || t=="upperbound") return {};
        if(t=="depth") {
            if(depth || !(in>>value) || !number(value,e.depth,256) || e.depth<=0) return {};
            depth=true;
        } else if(t=="multipv") {
            int n;if(multipv || !(in>>value) || !number(value,n,256) || n!=1) return {};
            multipv=true;
        } else if(t=="score") {
            if(score || !(in>>kind>>value) || (kind!="cp" && kind!="mate")) return {};
            e.score.mate=kind=="mate";
            if(!number(value,e.score.value,e.score.mate?10000:100000)) return {};
            e.score.white_wins=(e.score.value>0)==white;
            if(!white) e.score.value=-e.score.value;
            score=true;
        } else if(t=="pv") {
            while(in>>value) {if(!move_text(value) || e.pv.size()>=256) return {};e.pv.push_back(value);}
            break;
        }
    }
    if(!depth || !score || e.pv.empty()) return {};
    return e;
}
std::optional<Evaluation> terminal_evaluation(const Board& b) {
    auto outcome=b.outcome();if(outcome.empty()) return {};
    Evaluation e;
    if(outcome=="Мат") e.score={true,0,!b.white()};
    return e;
}
std::string score_text(const Score& s) {
    if(s.mate) return std::string("#")+(s.white_wins?"":"−")+std::to_string(std::abs(s.value));
    std::ostringstream out;out<<std::showpos<<std::fixed<<std::setprecision(2)<<s.value/100.;return out.str();
}
Quality classify(const Evaluation& before,const Evaluation& after,bool white,const std::string& played,bool forced,bool mate) {
    if(mate) return Quality::Mate;
    if(forced) return Quality::Forced;
    double loss=std::max(0.,expectation(before.score,white)-expectation(after.score,white));
    bool missed_mate=before.score.mate && before.score.white_wins==white &&
        (!after.score.mate || after.score.white_wins!=white);
    if(loss>=.30) return Quality::Blunder;
    if(loss>=.15) return Quality::Mistake;
    if(loss>=.07 || missed_mate) return Quality::Inaccuracy;
    if(loss<.02 && !before.pv.empty() && before.pv.front()==played) return Quality::Best;
    return Quality::Good;
}
const char* quality_name(Quality q) {
    switch(q) {
        case Quality::Best:return "Лучший";case Quality::Good:return "Хороший";
        case Quality::Inaccuracy:return "Неточность";case Quality::Mistake:return "Ошибка";
        case Quality::Blunder:return "Зевок";case Quality::Forced:return "Вынужденный";case Quality::Mate:return "Мат";case Quality::Draw:return "Ничья";
    }return "";
}
} // namespace machess
