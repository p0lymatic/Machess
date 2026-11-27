#pragma once
#include "model.hpp"
#include <functional>
#include <json-glib/json-glib.h>
#include <map>
namespace machess {
class Json {
    JsonParser *parser_ = nullptr;
    JsonNode *node_ = nullptr;
    explicit Json(JsonNode *n) : node_(n) {}

  public:
    explicit Json(const std::string &text);
    ~Json() {
        if (parser_)
            g_object_unref(parser_);
    }
    Json(const Json &) = delete;
    Json &operator=(const Json &) = delete;
    Json(Json &&o) noexcept : parser_(o.parser_), node_(o.node_) { o.parser_ = nullptr; }
    Json get(const char *k) const;
    std::string str(const char *k, const std::string &fallback = "") const;
    int64_t number(const char *k, int64_t fallback = 0) const;
    bool boolean(const char *k, bool fallback = false) const;
    bool has(const char *k) const;
    bool is_string(const char *k) const;
    std::vector<Json> array(const char *k) const;
};
class Ndjson {
    std::string buffer_;
    std::function<void(const std::string &)> line_;

  public:
    explicit Ndjson(std::function<void(const std::string &)> callback)
        : line_(std::move(callback)) {}
    void feed(const std::string &bytes);
    void finish();
};
struct Game {
    Board board;
    Clock clock;
    std::string id, initial_fen = "startpos", status = "", winner;
    std::string white_id, black_id, white_name, black_name;
    std::vector<std::string> moves, sans;
    std::optional<Move> last_animation;
    bool white_draw = false, black_draw = false, loaded = false;
    bool reconcile(const std::string &line, int64_t now);
    bool live() const { return loaded && (status == "started" || status == "created"); }
};
struct GameSummary {
    std::string id, opponent, color;
};
struct Challenge {
    std::string id, name, dest, speed, variant;
};
struct Events {
    std::map<std::string, GameSummary> games;
    std::map<std::string, Challenge> challenges;
    std::string notification;
    void consume(const std::string &line);
};
std::string urlencode(const std::string &value);
std::string form(const std::vector<std::pair<std::string, std::string>> &fields);
std::string read_token(const std::string &path);
bool valid_id(const std::string &value);
} // namespace machess
