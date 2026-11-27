#include "client.hpp"
#include <algorithm>
#include <stdexcept>
namespace machess {
void Client::changed() {
    if (on_change)
        on_change();
}
void Client::failed(const Response &r, const std::string &action) {
    if (r.cancelled)
        message = "Запрос отменён";
    else if (r.status == 401 || r.status == 403)
        message = "Нет доступа: проверьте токен и права";
    else if (r.status == 429)
        message = "Лимит запросов. Повтор через минуту";
    else if (!r.error.empty())
        message = action + ": " + r.error;
    else
        message = action + ": HTTP " + std::to_string(r.status);
}
void Client::connect(const std::string &token) {
    logout();
    token_ = token;
    auto gen = generation_;
    message = "Подключение…";
    account_request_ =
        http_.start({"GET", "/api/account", "", token_, false}, {}, [this, gen](Response r) {
            if (gen != generation_)
                return;
            account_request_ = 0;
            if (!r.ok()) {
                failed(r, "Вход");
                token_.clear();
                changed();
                return;
            }
            try {
                Json j(r.body);
                account_id = j.str("id");
                account_name = j.str("username");
                if (account_id.empty() || account_name.empty())
                    throw std::runtime_error("Нет данных аккаунта");
                authenticated = true;
                message = "Подключено";
                start_events();
                refresh_games();
            } catch (const std::exception &e) {
                message = e.what();
                token_.clear();
            }
            changed();
        });
    changed();
}
void Client::logout() {
    generation_++;
    game_generation_++;
    authenticated = events_ready = game_ready = false;
    event_retry_ = game_retry_ = 0;
    account_request_ = event_request_ = game_request_ = command_ = 0;
    http_.cancel_all();
    token_.clear();
    account_id.clear();
    account_name.clear();
    pending_move.clear();
    outgoing_challenge.clear();
    events = Events();
    game = Game();
    message = "Не подключено";
    changed();
}
void Client::start_events() {
    auto gen = generation_;
    events_ready = false;
    event_retry_ = 0;
    event_parser_ = std::make_shared<Ndjson>([this, gen](const std::string &line) {
        if (gen != generation_)
            return;
        events.consume(line);
        auto j = Json(line);
        auto type = j.str("type");
        if ((type == "challengeCanceled" || type == "challengeDeclined") &&
            j.get("challenge").str("id") == outgoing_challenge)
            outgoing_challenge.clear();
        if (type == "gameStart" && j.get("game").str("id") == outgoing_challenge)
            outgoing_challenge.clear();
        event_attempt_ = 0;
        if (!events.notification.empty())
            message = events.notification;
        changed();
    });
    auto parser = event_parser_;
    event_request_ = http_.start(
        {"GET", "/api/stream/event", "", token_, true},
        [this, gen, parser](const std::string &s) {
            if (gen != generation_)
                return;
            events_ready = true;
            parser->feed(s);
        },
        [this, gen, parser](Response r) {
            if (gen != generation_)
                return;
            try {
                if (r.ok())
                    parser->finish();
            } catch (const std::exception &e) {
                r.error = e.what();
            }
            event_request_ = 0;
            events_ready = false;
            if (r.cancelled)
                return;
            failed(r, "Поток событий");
            int delay = retry_delay(event_attempt_++, r.status, r.retry_after);
            if (delay >= 0 && authenticated)
                event_retry_ = monotonic_ms() + delay;
            changed();
        });
}
void Client::refresh_games() {
    if (!authenticated)
        return;
    auto gen = generation_;
    http_.start({"GET", "/api/account/playing", "", token_, false}, {}, [this, gen](Response r) {
        if (gen != generation_)
            return;
        if (!r.ok()) {
            failed(r, "Активные партии");
            changed();
            return;
        }
        try {
            Json j(r.body);
            std::map<std::string, GameSummary> list;
            for (auto &g : j.array("nowPlaying")) {
                auto id = g.str("gameId");
                if (valid_id(id))
                    list[id] = {id, g.get("opponent").str("username", "Соперник"), g.str("color")};
            }
            events.games = std::move(list);
        } catch (const std::exception &e) {
            message = e.what();
        }
        changed();
    });
}
void Client::close_game() {
    game_generation_++;
    game_retry_ = 0;
    game_ready = false;
    auto id = game_request_;
    game_request_ = 0;
    if (id)
        http_.cancel(id);
    pending_move.clear();
    game = Game();
    changed();
}
void Client::open_game(const std::string &id) {
    if (!authenticated || !valid_id(id))
        return;
    close_game();
    game.id = id;
    message = "Загрузка партии…";
    start_game();
    changed();
}
void Client::start_game() {
    if (!authenticated || game.id.empty())
        return;
    auto gen = generation_, gg = game_generation_;
    auto id = game.id;
    game_ready = false;
    game_retry_ = 0;
    game_parser_ = std::make_shared<Ndjson>([this, gen, gg](const std::string &line) {
        if (gen != generation_ || gg != game_generation_)
            return;
        Json j(line);
        bool full = j.str("type") == "gameFull";
        game.reconcile(line, monotonic_ms());
        if (full) {
            game_ready = true;
            game_attempt_ = 0;
            message = game.live() ? "Партия синхронизирована" : "Партия завершена";
        }
        if (!pending_move.empty() && ((game.moves.size() > pending_ply_) || !game.live()))
            pending_move.clear();
        changed();
    });
    auto parser = game_parser_;
    game_request_ = http_.start(
        {"GET", "/api/board/game/stream/" + urlencode(id), "", token_, true},
        [this, gen, gg, parser](auto s) {
            if (gen == generation_ && gg == game_generation_)
                parser->feed(s);
        },
        [this, gen, gg, parser](Response r) {
            if (gen != generation_ || gg != game_generation_)
                return;
            try {
                if (r.ok())
                    parser->finish();
            } catch (const std::exception &e) {
                r.error = e.what();
            }
            game_request_ = 0;
            game_ready = false;
            if (r.cancelled)
                return;
            if (game.loaded && !game.live()) {
                message = "Партия завершена";
                changed();
                return;
            }
            failed(r, "Поток партии");
            int delay = retry_delay(game_attempt_++, r.status, r.retry_after);
            if (delay >= 0)
                game_retry_ = monotonic_ms() + delay;
            changed();
        });
}
void Client::tick() {
    http_.pump();
    auto now = monotonic_ms();
    if (authenticated && event_retry_ && now >= event_retry_)
        start_events();
    if (authenticated && game_retry_ && now >= game_retry_)
        start_game();
    if (!pending_move.empty() && now - pending_since_ > 15000 && !command_) {
        pending_move.clear();
        game_ready = false;
        auto id = game_request_;
        game_generation_++;
        game_request_ = 0;
        if (id)
            http_.cancel(id);
        message = "Проверка хода на сервере…";
        start_game();
        changed();
    }
}
bool Client::post(const std::string &path, const std::string &body,
                  std::function<void(const Response &)> completed) {
    if (!authenticated || command_ || http_.cooldown_remaining())
        return false;
    auto gen = generation_;
    command_ =
        http_.start({"POST", path, body, token_, false}, {}, [this, gen, completed](Response r) {
            if (gen != generation_)
                return;
            command_ = 0;
            if (r.ok())
                message = "Готово";
            else
                failed(r, "Запрос");
            if (completed)
                completed(r);
            changed();
        });
    changed();
    return true;
}
bool Client::submit(const std::string &uci) {
    if (!can_play() || !game.board.find(uci) || command_ || http_.cooldown_remaining())
        return false;
    pending_move = uci;
    pending_ply_ = game.moves.size();
    pending_since_ = monotonic_ms();
    auto gg = game_generation_;
    bool ok = post("/api/board/game/" + urlencode(game.id) + "/move/" + urlencode(uci), "",
                   [this, gg](const Response &r) {
                       if (gg != game_generation_)
                           return;
                       if (!r.ok()) {
                           pending_move.clear();
                           if (r.status == 0 || r.cancelled) {
                               game_ready = false;
                               game_generation_++;
                               auto old = game_request_;
                               game_request_ = 0;
                               if (old)
                                   http_.cancel(old);
                               start_game();
                           }
                       } else if (!pending_move.empty())
                           message = "Ожидание подтверждения хода…";
                   });
    if (!ok)
        pending_move.clear();
    else
        message = "Отправка хода…";
    changed();
    return ok;
}
bool Client::challenge(const std::string &username) {
    if (!valid_id(username))
        return false;
    return post("/api/challenge/" + urlencode(username),
                form({{"rated", "false"},
                      {"clock.limit", "900"},
                      {"clock.increment", "10"},
                      {"variant", "standard"},
                      {"color", "random"}}),
                [this](const Response &r) {
                    if (r.ok())
                        try {
                            Json j(r.body);
                            outgoing_challenge = j.get("challenge").str("id");
                            message = "Вызов отправлен";
                        } catch (const std::exception &e) {
                            message = e.what();
                        }
                });
}
bool Client::accept_challenge(const std::string &id) {
    auto it = events.challenges.find(id);
    if (it == events.challenges.end())
        return false;
    auto &c = it->second;
    if (c.dest != account_id || c.variant != "standard" ||
        (c.speed != "rapid" && c.speed != "classical"))
        return false;
    return post("/api/challenge/" + urlencode(id) + "/accept", "", [this, id](const Response &r) {
        if (r.ok())
            events.challenges.erase(id);
    });
}
void Client::cancel_challenge() {
    if (outgoing_challenge.empty())
        return;
    auto id = outgoing_challenge;
    post("/api/challenge/" + urlencode(id) + "/cancel", "", [this](const Response &r) {
        if (r.ok())
            outgoing_challenge.clear();
    });
}
bool Client::game_action(const std::string &action) {
    if (!game_ready || !game.live() || !participant())
        return false;
    if (action != "resign" && action != "draw/yes" && action != "draw/no")
        return false;
    return post("/api/board/game/" + urlencode(game.id) + "/" + action, "");
}
void Client::cancel_request() {
    if (command_) {
        auto id = command_;
        http_.cancel(id);
    } else if (account_request_) {
        logout();
        message = "Вход отменён";
        changed();
    }
}
} // namespace machess
