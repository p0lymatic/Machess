#include "model.hpp"
#include "input.hpp"
#include <cmath>
#include <glib.h>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
using namespace machess;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x))                                                                                  \
            throw std::runtime_error(#x);                                                          \
    } while (0)
int main() {
    try {
        auto c = Config::validated(
            {{"accent", "#FF0011"}, {"light", "bogus"}, {"pieces", "wrong"}, {"duration", "-1"}});
        CHECK(c.accent == "#ff0011");
        CHECK(c.light == "#d6d6bd");
        CHECK(c.pieces == "classic");
        CHECK(c.duration == 320);
        std::string path = "/tmp/machess-config-" + std::to_string(getpid());
        c.board = "wood";
        c.pieces = "minimal";
        c.motion = "soft";
        c.save(path);
        auto loaded = Config::load(path);
        CHECK(loaded.board == "wood" && loaded.pieces == "minimal" && loaded.accent == c.accent &&
              loaded.motion == "soft");
        struct stat st {};
        CHECK(stat(path.c_str(), &st) == 0 && (st.st_mode & 0777) == 0600);
        unlink(path.c_str());
        CHECK(Config::load(path).duration == 320);
        // Missing/invalid keys must round-trip the approved default; mate effect is independent.
        auto effect_value = [&](const std::map<std::string,std::string>& values) {
            Config::validated(values).save(path);
            auto file=g_key_file_new();
            CHECK(g_key_file_load_from_file(file,path.c_str(),G_KEY_FILE_NONE,nullptr));
            auto value=g_key_file_get_string(file,"appearance","mate_effect",nullptr);
            std::string result=value?value:"";g_free(value);g_key_file_free(file);
            unlink(path.c_str());return result;
        };
        CHECK(effect_value({})=="porcelain");
        CHECK(effect_value({{"mate_effect","invalid"}})=="porcelain");
        CHECK(effect_value({{"mate_effect","Burst"}})=="porcelain");
        CHECK(effect_value({{"mate_effect","burst"}})=="burst");
        CHECK(g_file_set_contents(path.c_str(),"[appearance]\nmotion=soft\nduration=240\npieces=minimal\n",-1,nullptr));
        auto legacy=Config::load(path);unlink(path.c_str());
        CHECK(legacy.mate_effect=="porcelain" && legacy.motion=="soft" && legacy.duration==240 && legacy.pieces=="minimal");
        auto burst_config=Config::validated({{"mate_effect","burst"},{"motion","off"},{"duration","240"}});
        burst_config.save(path);auto burst_loaded=Config::load(path);unlink(path.c_str());
        CHECK(burst_loaded.motion=="off" && burst_loaded.duration==240);
        burst_loaded.save(path);
        auto effect_file=g_key_file_new();CHECK(g_key_file_load_from_file(effect_file,path.c_str(),G_KEY_FILE_NONE,nullptr));
        auto effect=g_key_file_get_string(effect_file,"appearance","mate_effect",nullptr);
        CHECK(effect && std::string(effect)=="burst");g_free(effect);g_key_file_free(effect_file);unlink(path.c_str());
        auto a = pose(0, "expressive"), z = pose(1, "expressive"), mid = pose(.5, "expressive");
        CHECK(a.p == 0 && a.scale == 1 && a.lift == 0 && z.p == 1 && z.scale == 1 && z.lift == 0 &&
              z.shadow == 0);
        CHECK(mid.p > .9 && mid.lift > 4 && mid.scale > 1.05);
        Animation flight;
        flight.start({12, 28, 0}, 'P', 1000, 320, "expressive");
        CHECK(flight.active(1100));
        CHECK(std::abs(flight.sample(1160).p - mid.p) < 1e-9);
        flight.finish();
        CHECK(!flight.active(1160));
        flight.start({52, 36, 0}, 'p', 1200, 300, "soft");
        CHECK(flight.move.from == 52 && flight.sample(1500).p == 1);
        flight.start({6, 21, 0}, 'N', 1600, 320, "off");
        CHECK(!flight.active(1600));
        // Porcelain is visual only: exact Voronoi partition and bounded time poses.
        CHECK(porcelain_shard(72, 25) == 0 && porcelain_shard(103, 111) == 8);
        for (int y=0;y<144;y++) for(int x=0;x<144;x++)
            CHECK(porcelain_shard(x,y)>=0 && porcelain_shard(x,y)<9);
        MateAnimation mate;
        mate.start(60, 1000, 320, "expressive");
        CHECK(mate.active(1000) && mate.square==60);
        auto initial=mate.sample(0,1000), lifted=mate.sample(0,1500), end=mate.sample(0,2280);
        CHECK(initial.alpha==1 && initial.dx==0 && initial.dy==0 && initial.angle==0);
        CHECK(lifted.dy<0 && lifted.angle!=0);
        CHECK(end.alpha==0 && !mate.active(2280));
        auto full=mate.sample(8,1700);
        mate.start(60,1000,320,"soft");auto soft=mate.sample(8,1700);
        CHECK(std::abs(soft.dx)<std::abs(full.dx) && std::abs(soft.angle)<std::abs(full.angle));
        mate.cancel();CHECK(!mate.active(1100));
        mate.start(60,1000,320,"off");CHECK(!mate.active(1000));
        // A deterministic normalized overlay must reach the whole board from any king square.
        CHECK(burst_shard_count>9 && burst_shard_count<=48);
        for(int y=0;y<144;y++)for(int x=0;x<144;x++)
            CHECK(burst_shard(x,y)>=0 && burst_shard(x,y)<burst_shard_count);
        Board untouched;auto fen=untouched.fen();auto legal=untouched.legal().size();
        for(auto origin: {std::pair<double,double>{.0625,.0625},{.9375,.9375},{.5,.9375},{.5,.5}}) {
            mate.start(60,1000,320,"expressive","burst");
            CHECK(mate.effect=="burst" && mate.fragment_count()==burst_shard_count);
            bool quadrants[4]={};double farthest=0;
            for(int i=0;i<burst_shard_count;i++) {
                for(int elapsed: {-30,0,150,400,800,1100,1280,2000}) {
                    auto p=mate.sample_burst(i,1000+elapsed,origin.first,origin.second);
                    auto repeat=mate.sample_burst(i,1000+elapsed,origin.first,origin.second);
                    CHECK(std::isfinite(p.dx) && std::isfinite(p.dy) && std::isfinite(p.angle));
                    CHECK(p.alpha>=0 && p.alpha<=1 && p.dx==repeat.dx && p.dy==repeat.dy && p.angle==repeat.angle);
                    if(elapsed<=0)CHECK(p.dx==0 && p.dy==0 && p.angle==0 && p.alpha==1);
                    if(elapsed>=1280)CHECK(p.alpha==0);
                }
                auto p=mate.sample_burst(i,1800,origin.first,origin.second);
                double x=origin.first+p.dx,y=origin.second+p.dy;
                CHECK(x>0 && x<1 && y>0 && y<1 && p.alpha>.8);
                quadrants[(x>.5?1:0)+(y>.5?2:0)]=true;
                farthest=std::max(farthest,std::hypot(p.dx,p.dy));
            }
            for(bool reached:quadrants)CHECK(reached);
            CHECK(farthest>.55);
        }
        CHECK(untouched.fen()==fen && untouched.legal().size()==legal);
        mate.start(60,1000,320,"soft","burst");
        CHECK(mate.effect=="porcelain" && mate.fragment_count()==9);
        auto restrained=mate.sample(8,1700);CHECK(restrained.dx==soft.dx && restrained.dy==soft.dy);
        mate.start(60,1000,320,"off","burst");CHECK(!mate.enabled && !mate.active(1000));
        mate.start(60,1000,320,"expressive","burst");mate.cancel();CHECK(!mate.enabled && mate.square==-1);
        mate.start(4,2000,240,"expressive");CHECK(mate.effect=="porcelain" && mate.fragment_count()==9);
        BoardInput keys;
        auto type=[&](const std::string& s){for(char ch:s)keys.type(ch);};
        type("E2");CHECK(!keys.visible && keys.cursor==12);auto cmd=keys.enter();CHECK(cmd.kind==BoardCommand::Square && cmd.to==12);
        type("e4");cmd=keys.enter();CHECK(cmd.kind==BoardCommand::Square && cmd.to==28);
        type("e2e4");cmd=keys.enter();CHECK(cmd.kind==BoardCommand::Move && cmd.from==12 && cmd.to==28 && !cmd.promotion);
        type("a7a8N");cmd=keys.enter();CHECK(cmd.kind==BoardCommand::Move && cmd.promotion=='n');
        for(auto bad:{"e9","2e","e2e9","e2e4q","abc","e2e4nn","e2e4xxxxxx"}) {
            type(bad);cmd=keys.enter();CHECK(cmd.kind==BoardCommand::Invalid && keys.buffer.empty());
        }
        type("e3");CHECK(keys.backspace() && keys.buffer=="e");type("2");CHECK(keys.enter().to==12);
        type("e");CHECK(keys.escape() && keys.buffer.empty());CHECK(!keys.escape());
        type("e");keys.arrow(0,0,false);CHECK(keys.buffer.empty());
        keys.cursor=0;keys.arrow(-1,0,false);CHECK(keys.cursor==0 && keys.visible);
        keys.arrow(0,-1,false);CHECK(keys.cursor==8); // visual up = rank up
        keys.arrow(1,0,true);CHECK(keys.cursor==8); // visual right = file down, edge clamp
        keys.cursor=63;keys.arrow(0,1,true);CHECK(keys.cursor==63);
        keys.cursor=28;keys.arrow(-1,0,true);CHECK(keys.cursor==29);
        keys.arrow(0,-1,true);CHECK(keys.cursor==21);
        CHECK(keys.enter().to==21);keys.reset();CHECK(!keys.visible && keys.buffer.empty());
        FullscreenState fs;
        CHECK(fs.toggle() && !fs.actual && fs.requested); // request alone proves nothing
        fs.observe(false);CHECK(!fs.actual && !fs.requested); // WM rejection
        fs.toggle();fs.observe(true);CHECK(fs.actual && fs.requested);
        CHECK(!fs.toggle() && fs.actual);fs.observe(false);CHECK(!fs.actual);
        CHECK(!Config::validated({{"fullscreen","bogus"}}).fullscreen);
        CHECK(Config::validated({{"fullscreen","true"}}).fullscreen);
        c.fullscreen=true;c.save(path);CHECK(Config::load(path).fullscreen);unlink(path.c_str());
        Clock clock;
        clock.set(900000, 880000, true, 1000, true);
        CHECK(clock.remaining(true, 3500) == 897500);
        CHECK(clock.remaining(false, 3500) == 880000);
        clock.set(897500, 880000, false, 3500, false);
        CHECK(clock.remaining(false, 9000) == 880000);
        CHECK(retry_delay(0, 503, 0) == 1000);
        CHECK(retry_delay(10, 503, 0) == 30000);
        CHECK(retry_delay(0, 429, 5) >= 60000);
        CHECK(retry_delay(1, 401, 0) == -1);
        std::cout << "model: config validation/atomic persistence, animation "
                     "endpoints/interruption, clocks/backoff OK\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
