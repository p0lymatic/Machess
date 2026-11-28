#pragma once
#include "engine.hpp"
#include <array>
namespace machess {
struct AccuracySummary {
    size_t total=0, evaluated=0, scored=0, forced=0;
    double sum=0;
    std::array<size_t,8> categories{};
    std::optional<double> accuracy() const {
        if(!scored) return {};
        return sum/scored;
    }
};
// In-memory versioned cache only: never writes to the game save or imports scores.
class Review {
    Uci engine_;
    Session game_;
    std::vector<std::optional<Evaluation>> evaluations_;
    std::vector<bool> whites_, forced_, mates_;
    unsigned generation_=0;
    size_t pending_=0;
    bool running_=false, live_online_=false;
    std::string key_, source_key_;
  public:
    explicit Review(int deadline_ms=8000):engine_(deadline_ms) {}
    std::string error, identity;
    bool open(const Session&, const std::string& executable="");
    void cancel();
    void set_live_online(bool live) {live_online_=live;if(live) cancel();}
    void tick();
    bool running() const {return running_;}
    bool active() const {return engine_.active();}
    bool reaped() const {return engine_.reaped();}
    size_t evaluated() const;
    bool complete() const {return !evaluations_.empty() && evaluated()==evaluations_.size();}
    const auto& evaluations() const {return evaluations_;}
    const auto& game() const {return game_;}
    const auto& key() const {return key_;}
    AccuracySummary summary(bool white) const;
    std::optional<Quality> quality(size_t ply) const;
};
} // namespace machess
