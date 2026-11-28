#include "review.hpp"
#include <glib.h>
#include <algorithm>
#include <sys/stat.h>
namespace machess {
size_t Review::evaluated() const {
    return std::count_if(evaluations_.begin(),evaluations_.end(),[](const auto& e){return bool(e);});
}
void Review::cancel() {++generation_;running_=false;engine_.stop();}
bool Review::open(const Session& game,const std::string& executable) {
    cancel();error.clear();
    try {
        if(live_online_ || !game.completed()) {error="Разбор доступен после партии";return false;}
        auto b=game.replay();(void)b;
        auto exe=executable.empty()?Uci::discover():executable;
        struct stat st{};stat(exe.c_str(),&st);
        std::string source="review-v1/350ms/depth16/nodes150000/threads1/hash16\n"+exe+"\n"+
            std::to_string(st.st_size)+"/"+std::to_string(st.st_mtim.tv_sec)+"/"+std::to_string(st.st_mtim.tv_nsec)+"\n"+
            game.mode+"/"+game.online_id+"/"+game.owner+"/"+game.server_status+"/"+game.server_winner+"/"+game.terminal+"\n"+game.start_fen;
        for(auto& u:game.moves) source+="\n"+u;
        auto raw=g_compute_checksum_for_string(G_CHECKSUM_SHA256,source.data(),source.size());std::string fingerprint=raw;g_free(raw);
        if(fingerprint!=source_key_) {
            source_key_=fingerprint;key_=fingerprint;identity.clear();game_=game;
            evaluations_.assign(game.moves.size()+1,{});whites_.clear();forced_.clear();mates_.clear();
            auto pos=Board::from_fen(game.start_fen);
            for(size_t i=0;i<=game.moves.size();i++) {
                evaluations_[i]=terminal_evaluation(pos);
                if(i==game.moves.size()) break;
                whites_.push_back(pos.white());forced_.push_back(pos.legal().size()==1);
                pos.play_uci(game.moves[i]);mates_.push_back(pos.outcome()=="Мат");
            }
        }
        if(complete()) return true;
        EngineSettings settings;settings.executable=exe;settings.level=8;
        engine_.start(settings,generation_,true);running_=engine_.active();
        if(!engine_.error.empty()) error=engine_.error;
        return true; // Engine failures are recoverable review states.
    } catch(const std::exception& e) {error=e.what();cancel();return false;}
}
void Review::tick() {
    engine_.tick();
    if(!running_) return;
    if(live_online_) {cancel();return;}
    if(!engine_.error.empty()) {error=engine_.error;cancel();return;}
    if(auto reply=engine_.take()) {
        if(reply->generation==generation_ && reply->evaluation) evaluations_[pending_]=reply->evaluation;
    }
    if(complete()) {cancel();return;}
    if(engine_.ready()) {
        identity=engine_.identity;key_=source_key_+"/"+identity;
        auto next=std::find_if(evaluations_.begin(),evaluations_.end(),[](const auto& e){return !e;});
        pending_=std::distance(evaluations_.begin(),next);
        try {engine_.analyse(game_,pending_,generation_);}
        catch(const std::exception& e) {error=e.what();cancel();}
    }
}
AccuracySummary Review::summary(bool white) const {
    AccuracySummary s;
    for(size_t i=0;i<whites_.size();i++) {
        if(whites_[i]!=white) continue;
        ++s.total;
        auto q=quality(i);if(!q) continue;
        ++s.evaluated;++s.categories[int(*q)];
        if(forced_[i]) {++s.forced;continue;}
        ++s.scored;
        s.sum+=move_accuracy(evaluations_[i]->score,evaluations_[i+1]->score,white);
    }
    return s;
}
std::optional<Quality> Review::quality(size_t ply) const {
    if(ply>=game_.moves.size() || !evaluations_[ply] || !evaluations_[ply+1]) return {};
    return classify(*evaluations_[ply],*evaluations_[ply+1],whites_[ply],game_.moves[ply],forced_[ply],mates_[ply]);
}
} // namespace machess
