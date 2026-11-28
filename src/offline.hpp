#pragma once
#include "engine.hpp"
namespace machess {
// The sole owner of offline game truth. Every mutation is durable before publishing.
class Offline {
    SessionStore& store_;
    Session record_;
    Board board_;
    std::vector<std::string> sans_;
    Uci engine_;
    unsigned generation_=1;
    bool requested_=false, halted_=false, paused_=false, damaged_=false;
    bool commit(Session next, bool replacement=false);
    bool apply(const std::string& uci);
  public:
    std::string error;
    std::optional<Move> applied;
    explicit Offline(SessionStore&);
    const Session& record() const {return record_;}
    const Board& board() const {return board_;}
    const std::vector<std::string>& sans() const {return sans_;}
    bool bot_turn() const;
    bool can_human() const;
    bool complete_online(const Session&);
    bool replace(const Session&); // archives previous file before atomic replacement
    bool human_move(const std::string&);
    bool finish(const std::string& terminal);
    bool flip(bool flipped);
    bool to_local();
    bool configure(const EngineSettings&);
    void retry();
    void pause();
    void tick();
    bool engine_searching() const {return engine_.searching();}
    bool engine_active() const {return engine_.active();}
    bool damaged() const {return damaged_;}
};
} // namespace machess
