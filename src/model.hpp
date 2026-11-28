#pragma once
#include "chess.hpp"
#include <cstdint>
#include <map>
#include <string>
namespace machess {
struct Config {
    std::string accent = "#a7c881", light = "#d6d6bd", dark = "#7c8765", mark = "#ddd785";
    std::string pieces = "classic", board = "flat", motion = "expressive";
    std::string mate_effect = "porcelain";
    int duration = 320;
    bool fullscreen=false;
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
// Normalized to the approved 144px king study; cached raster partition uses these seeds.
int porcelain_shard(double x, double y);
constexpr int burst_shard_count=24;
int burst_shard(double x, double y);
struct ShardPose { double dx=0, dy=0, angle=0, alpha=1; };
struct MateAnimation {
    int square=-1;
    int64_t start_ms=0;
    int duration=1280;
    std::string mode="off", effect="porcelain";
    bool enabled=false;
    void start(int sq, int64_t now, int ms, const std::string& style,
               const std::string& mate_effect="porcelain");
    int fragment_count() const {return effect=="burst"?burst_shard_count:9;}
    // Displacements in board widths, from the visual king center (after flip).
    ShardPose sample_burst(int shard, int64_t now, double origin_x, double origin_y) const;
    bool active(int64_t now) const;
    ShardPose sample(int shard, int64_t now, double center_x=-1) const;
    void cancel() {enabled=false;square=-1;}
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
