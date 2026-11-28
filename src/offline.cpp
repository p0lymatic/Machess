#include "offline.hpp"
namespace machess {
Offline::Offline(SessionStore& s):store_(s) {
    try {auto saved=store_.load();if(saved) {record_=*saved;board_=record_.replay(&sans_);}}
    catch(...) {damaged_=true;halted_=true;error="Сохранение повреждено. Новая партия сохранит архив";}
}
bool Offline::commit(Session next,bool replacement) {
    try {
        std::vector<std::string> sans;auto b=next.replay(&sans);
        if(damaged_ && !replacement) return false;
        store_.save(next,replacement);
        record_=std::move(next);board_=std::move(b);sans_=std::move(sans);damaged_=false;error.clear();return true;
    } catch(const std::exception& e) {error=std::string("Партия не сохранена: ")+e.what();return false;}
}
bool Offline::bot_turn() const {
    return !damaged_ && !paused_ && record_.mode=="bot" && record_.terminal=="playing" && board_.outcome().empty() && board_.white()!=record_.human_white;
}
bool Offline::can_human() const {
    return !damaged_ && !paused_ && record_.mode!="online" && record_.terminal=="playing" && board_.outcome().empty() && (record_.mode=="local" || board_.white()==record_.human_white);
}
void Offline::pause() {paused_=true;requested_=false;++generation_;engine_.stop();}
void Offline::retry() {paused_=false;halted_=false;requested_=false;++generation_;engine_.stop();engine_.error.clear();error.clear();}
bool Offline::complete_online(const Session& s) {
    if(record_.mode!="online" || s.mode!="online" || s.online_id!=record_.online_id || s.owner!=record_.owner ||
       s.terminal!="finished" || !confirmed_finish(s.server_status,s.server_winner)) return false;
    pause();return commit(s);
}
bool Offline::replace(const Session& s) {
    bool was_paused=paused_, was_halted=halted_;
    pause();
    if(!commit(s,true)) {paused_=was_paused;halted_=was_halted;return false;}
    applied.reset();retry();return true;
}
bool Offline::apply(const std::string& u) {
    auto m=board_.find(u);if(!m) return false;
    auto next=record_;next.moves.push_back(u);
    auto b=board_;b.play(*m);if(!b.outcome().empty()) next.terminal="finished";
    if(!commit(next)) {halted_=true;engine_.stop();return false;}
    applied=m;requested_=false;return true;
}
bool Offline::human_move(const std::string& u) {return can_human() && apply(u);}
bool Offline::finish(const std::string& terminal) {
    if(record_.mode=="online" || record_.terminal!="playing" || !board_.outcome().empty()) return false;
    if(terminal!="draw" && terminal!="resigned") return false;
    auto next=record_;next.terminal=terminal;
    if(!commit(next)) return false;
    pause();return true;
}
bool Offline::flip(bool flipped) {auto next=record_;next.flipped=flipped;return commit(next);}
bool Offline::to_local() {
    pause();auto next=record_;next.mode="local";
    if(!commit(next)) return false;
    retry();return true;
}
bool Offline::configure(const EngineSettings& s) {
    pause();auto next=record_;next.engine=s;
    if(!commit(next)) return false;
    retry();return true;
}
void Offline::tick() {
    engine_.tick();
    if(record_.mode!="bot" || paused_ || damaged_ || record_.terminal!="playing" || !board_.outcome().empty()) {
        if(engine_.active()) engine_.stop();
        return;
    }
    if(!engine_.error.empty()) {error=engine_.error;halted_=true;return;}
    if(auto r=engine_.take()) {
        if(r->generation==generation_ && requested_ && bot_turn()) apply(r->uci);
    }
    if(bot_turn() && !halted_ && !requested_) {
        if(!engine_.active()) engine_.start(record_.engine,generation_);
        else if(engine_.ready()) {
            if(record_.engine.identity!=engine_.identity) {
                auto next=record_;next.engine.identity=engine_.identity;
                if(!commit(next)) {halted_=true;engine_.stop();return;}
            }
            engine_.search(record_,generation_);requested_=true;
        }
        if(!engine_.error.empty()) {error=engine_.error;halted_=true;}
    }
}
} // namespace machess
