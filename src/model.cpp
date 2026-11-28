#include "model.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <fcntl.h>
#include <glib.h>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
namespace machess {
Config Config::validated(const std::map<std::string, std::string> &v) {
    Config c;
    auto color = [&](const char *k, std::string &out) {
        auto i = v.find(k);
        if (i == v.end())
            return;
        auto s = i->second;
        if (s.size() != 7 || s[0] != '#' ||
            !std::all_of(s.begin() + 1, s.end(),
                         [](unsigned char ch) { return std::isxdigit(ch); }))
            return;
        std::transform(s.begin(), s.end(), s.begin(),
                       [](unsigned char ch) { return std::tolower(ch); });
        out = s;
    };
    color("accent", c.accent);
    color("light", c.light);
    color("dark", c.dark);
    color("mark", c.mark);
    auto choice = [&](const char *k, std::string &out,
                      std::initializer_list<const char *> choices) {
        auto i = v.find(k);
        if (i == v.end())
            return;
        for (auto s : choices)
            if (i->second == s)
                out = s;
    };
    choice("pieces", c.pieces, {"classic", "geometric", "minimal"});
    choice("board", c.board, {"flat", "wood", "tournament"});
    choice("motion", c.motion, {"off", "soft", "expressive"});
    choice("mate_effect", c.mate_effect, {"porcelain", "burst"});
    auto i = v.find("duration");
    if (i != v.end())
        for (int d : {240, 300, 320, 360})
            if (i->second == std::to_string(d))
                c.duration = d;
    auto fs=v.find("fullscreen");
    if(fs!=v.end() && fs->second=="true")c.fullscreen=true;
    return c;
}
Config Config::load(const std::string &path) {
    GKeyFile *f = g_key_file_new();
    std::map<std::string, std::string> values;
    if (g_key_file_load_from_file(f, path.c_str(), G_KEY_FILE_NONE, nullptr))
        for (auto k :
             {"accent", "light", "dark", "mark", "pieces", "board", "motion", "mate_effect", "duration"}) {
            gchar *s = g_key_file_get_string(f, "appearance", k, nullptr);
            if (s) {
                values[k] = s;
                g_free(s);
            }
        }
    auto fs=g_key_file_get_string(f,"window","fullscreen",nullptr);
    if(fs){values["fullscreen"]=fs;g_free(fs);}
    g_key_file_free(f);
    return validated(values);
}
void Config::save(const std::string &path) const {
    gchar *dir = g_path_get_dirname(path.c_str());
    if (g_mkdir_with_parents(dir, 0700) < 0) {
        g_free(dir);
        throw std::runtime_error("Не удалось создать каталог настроек");
    }
    g_free(dir);
    GKeyFile *f = g_key_file_new();
    for (auto kv : std::map<std::string, std::string>{{"accent", accent},
                                                      {"light", light},
                                                      {"dark", dark},
                                                      {"mark", mark},
                                                      {"pieces", pieces},
                                                      {"board", board},
                                                      {"motion", motion},
                                                      {"mate_effect", mate_effect},
                                                      {"duration", std::to_string(duration)}})
        g_key_file_set_string(f, "appearance", kv.first.c_str(), kv.second.c_str());
    g_key_file_set_string(f,"window","fullscreen",fullscreen?"true":"false");
    gsize len = 0;
    gchar *data = g_key_file_to_data(f, &len, nullptr);
    g_key_file_free(f);
    std::string tmp = path + ".XXXXXX";
    int fd = g_mkstemp_full(&tmp[0], O_RDWR | O_CLOEXEC, 0600);
    bool ok = fd >= 0;
    gsize n = 0;
    while (ok && n < len) {
        ssize_t w = write(fd, data + n, len - n);
        if (w <= 0)
            ok = false;
        else
            n += w;
    }
    g_free(data);
    if (fd >= 0) {
        if (fsync(fd) != 0)
            ok = false;
        if (close(fd) != 0)
            ok = false;
    }
    if (ok)
        ok = rename(tmp.c_str(), path.c_str()) == 0;
    if (!ok) {
        unlink(tmp.c_str());
        throw std::runtime_error("Не удалось сохранить настройки");
    }
}
Pose pose(double t, const std::string &mode) {
    t = std::clamp(t, 0., 1.);
    if (mode == "off")
        return {};
    double wave = (t == 0 || t == 1) ? 0 : std::sin(3.141592653589793 * t);
    return {1 - std::pow(1 - t, 4), (mode == "expressive" ? 5 : 1.6) * wave,
            1 + (mode == "expressive" ? .055 : .018) * wave, wave};
}
void Animation::start(Move m, char p, int64_t now, int ms, const std::string &style) {
    move = m;
    piece = p;
    start_ms = now;
    duration = std::max(1, ms);
    mode = style;
    enabled = style != "off";
}
Pose Animation::sample(int64_t now) const {
    return enabled ? pose(double(now - start_ms) / duration, mode) : Pose{};
}
bool Animation::active(int64_t now) const {
    return enabled && now < start_ms + duration;
}
namespace {
constexpr double seeds[9][2]={{72,25},{52,50},{91,53},{37,76},{72,78},{108,76},{43,111},{74,110},{103,111}};
// Fixed per-shard variation: deterministic across interruption, resize and repaint.
constexpr double drift[9]={-.523675625,.539833346,-.017568052,-.964813477,-.899849451,.419460025,.372070879,.415582592,-.610195469};
constexpr double twist[9]={-.693713846,-.543070630,-.503961905,.960379740,-.312127953,.130129448,-.384116084,-.139099211,.756466635};
}
int porcelain_shard(double x,double y) {
    int best=0;double distance=1e30;
    for(int i=0;i<9;i++) {double d=std::pow(x-seeds[i][0],2)+std::pow(y-seeds[i][1],2);
        if(d<distance){distance=d;best=i;}}
    return best;
}
int burst_shard(double x,double y) {
    // Irregular, bounded Voronoi mosaic; evaluated only once while caching the king.
    int best=0;double distance=1e30;
    for(int i=0;i<burst_shard_count;i++) {
        double sx=37+(i%4)*23+((i*13)%11-5);
        double sy=21+(i/4)*21+((i*7)%9-4);
        double d=(x-sx)*(x-sx)+(y-sy)*(y-sy);
        if(d<distance){distance=d;best=i;}
    }
    return best;
}
void MateAnimation::start(int sq,int64_t now,int ms,const std::string& style,const std::string& mate_effect) {
    square=sq;start_ms=now;duration=std::max(1,ms)*4;mode=style;enabled=style!="off";
    effect=style=="expressive" && mate_effect=="burst"?"burst":"porcelain";
}
bool MateAnimation::active(int64_t now) const {return enabled && now<start_ms+duration;}
ShardPose MateAnimation::sample(int shard,int64_t now,double center_x) const {
    double t=std::clamp(double(now-start_ms)/duration,0.,1.);
    double amount=mode=="soft"?.28:1.;
    // Brief anticipation; then the approved style0 lift, quadratic fall and late fade.
    if(t<.102) return {amount*1.4*std::sin(t/.102*6.283185),0,0,1};
    double u=(t-.102)/.898;
    return {amount*(((center_x<0?seeds[shard][0]:center_x)-72)*.9+drift[shard]*18)*(1-std::pow(1-u,2)),
        amount*(-27*std::sin(3.141592653589793*u)+86*u*u),
        amount*twist[shard]*115*u*3.141592653589793/180,
        u<.76?1:std::max(0.,(1-u)/.24)};
}
ShardPose MateAnimation::sample_burst(int shard,int64_t now,double origin_x,double origin_y) const {
    // No mutable RNG, allocations or frame-step integration: repaint/resize cannot accumulate error.
    int i=std::clamp(shard,0,burst_shard_count-1);
    double t=std::clamp(double(now-start_ms)/duration,0.,1.);
    if(t<=.065)return {};
    double u=(t-.065)/.935, travel=1-std::pow(1-u,3);
    // Stratified screen-aware endpoints fan into all board quadrants even from a corner.
    int target=(i*7+std::max(0,square)*5)%burst_shard_count;
    double tx=.07+(target%6)*.172+((i*11)%7-3)*.004;
    double ty=.08+(target/6)*.27+((i*17)%9-4)*.004;
    double twist=((i*19)%23-11)/11.;
    return {(tx-origin_x)*travel,
        (ty-origin_y)*travel-.045*std::sin(3.141592653589793*u)+.025*u*u,
        twist*4.7*u,
        u<.68?1:std::max(0.,(1-u)/.32)};
}
void Clock::set(int64_t w, int64_t b, bool turn, int64_t now, bool run) {
    white_ms = std::max(int64_t(0), w);
    black_ms = std::max(int64_t(0), b);
    white_turn = turn;
    received = now;
    running = run;
}
int64_t Clock::remaining(bool w, int64_t now) const {
    return std::max(int64_t(0),
                    (w ? white_ms : black_ms) -
                        (running && w == white_turn ? std::max(int64_t(0), now - received) : 0));
}
int retry_delay(unsigned a, int status, int after) {
    if (status == 401 || status == 403 || status == 404)
        return -1;
    if (status == 429)
        return std::clamp(after, 60, 3600) * 1000;
    return std::min(30000, 1000 * (1 << std::min(a, 5u)));
}
int64_t monotonic_ms() {
    return g_get_monotonic_time() / 1000;
}
} // namespace machess
