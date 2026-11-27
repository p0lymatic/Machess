#pragma once
#include "chess.hpp"
#include <cstdint>
#include <map>
#include <string>
namespace machess {
struct Config {
    std::string accent = "#a7c881", light = "#d6d6bd", dark = "#7c8765", mark = "#ddd785";
    std::string pieces = "classic", board = "flat", motion = "expressive";
    int duration = 320;
    static Config validated(const std::map<std::string, std::string> &values);
    static Config load(const std::string &path);
    void save(const std::string &path) const;
};
struct Pose {
    double p = 1, lift = 0, scale = 1, shadow = 0;
};
Pose pose(double t, const std::string &mode);
struct Animation {
    Move move;
    char piece = '.';
    int64_t start_ms = 0;
    int duration = 0;
    std::string mode = "off";
    bool enabled = false;
    void start(Move m, char p, int64_t now, int ms, const std::string &style);
    Pose sample(int64_t now) const;
    bool active(int64_t now) const;
    void finish() { enabled = false; }
};
struct Clock {
    int64_t white_ms = 0, black_ms = 0, received = 0;
    bool white_turn = true, running = false;
    void set(int64_t w, int64_t b, bool turn, int64_t now, bool run);
    int64_t remaining(bool white, int64_t now) const;
};
int retry_delay(unsigned attempt, int http_status, int retry_after_seconds);
int64_t monotonic_ms();
} // namespace machess
