#pragma once
#include "http.hpp"
namespace machess {
class Client {
    Http http_;
    std::string token_;
    unsigned generation_ = 0, game_generation_ = 0;
    unsigned account_request_ = 0, event_request_ = 0, game_request_ = 0, command_ = 0;
    unsigned event_attempt_ = 0, game_attempt_ = 0;
    int64_t event_retry_ = 0, game_retry_ = 0, pending_since_ = 0;
    std::shared_ptr<Ndjson> event_parser_, game_parser_;
    size_t pending_ply_ = 0;
    void start_events();
    void start_game();
    void changed();
    void failed(const Response &r, const std::string &action);
    bool post(const std::string &path, const std::string &body,
              std::function<void(const Response &)> completed = {});

  public:
    bool authenticated = false, events_ready = false, game_ready = false;
    std::string account_id, account_name, message = "Не подключено", pending_move,
                                          outgoing_challenge;
    Events events;
    Game game;
    std::function<void()> on_change;
    explicit Client(std::string base = "https://lichess.org") : http_(std::move(base)) {}
    void connect(const std::string &token);
    void logout();
    void tick();
    void refresh_games();
    void open_game(const std::string &id);
    void close_game();
    bool own_white() const { return game.white_id == account_id; }
    bool participant() const {
        return !account_id.empty() && (game.white_id == account_id || game.black_id == account_id);
    }
    bool can_play() const {
        return authenticated && game_ready && game.live() && participant() &&
               game.board.white() == own_white() && pending_move.empty();
    }
    bool submit(const std::string &uci);
    bool challenge(const std::string &username);
    bool accept_challenge(const std::string &id);
    void cancel_challenge();
    bool game_action(const std::string &action);
    bool busy() const { return command_ != 0 || account_request_ != 0; }
    void cancel_request();
    int64_t cooldown() const { return http_.cooldown_remaining(); }
};
} // namespace machess
