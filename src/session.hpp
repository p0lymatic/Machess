#pragma once
#include "chess.hpp"
#include <optional>
namespace machess {
struct ThinkLimit { int milliseconds, depth, nodes; };
ThinkLimit think_limit(int level);
bool confirmed_finish(const std::string& status, const std::string& winner);
struct EngineSettings {
    std::string executable; // empty: system Stockfish
    std::string profile = "stockfish", weights, identity; // weights kept for old save compatibility
    int level = 3;
};
struct Session {
    std::string mode = "local", start_fen = Board().fen(), terminal = "playing";
    bool human_white = true, flipped = false;
    EngineSettings engine;
    std::vector<std::string> moves;
    std::string online_id, owner;
    std::string server_status, server_winner; // only server-confirmed completed online history
    Board replay(std::vector<std::string>* sans = nullptr) const;
    bool completed() const;
};
class SessionStore {
    int dir_ = -1, lock_ = -1;
  public:
    explicit SessionStore(const std::string& directory);
    ~SessionStore();
    SessionStore(const SessionStore&) = delete;
    SessionStore& operator=(const SessionStore&) = delete;
    std::optional<Session> load() const;
    void save(const Session&, bool replace = false) const;
    void archive() const;
};
} // namespace machess
