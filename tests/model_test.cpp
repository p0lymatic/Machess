#include "model.hpp"
#include <cmath>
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
