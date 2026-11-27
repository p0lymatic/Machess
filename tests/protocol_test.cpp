#include "protocol.hpp"
#include <fstream>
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
        Json unusual(R"({"text":{},"count":[],"flag":null})");
        CHECK(unusual.str("text", "fallback") == "fallback");
        CHECK(unusual.number("count", 7) == 7 && !unusual.boolean("flag"));
        std::vector<std::string> lines;
        Ndjson nd([&](const std::string &s) {
            Json j(s);
            lines.push_back(j.str("type"));
        });
        nd.feed("\n{\"type\":\"game");
        nd.feed("Start\"}\r\n\n{\"type\":\"gameFinish\"}\n");
        nd.finish();
        CHECK(lines == std::vector<std::string>({"gameStart", "gameFinish"}));
        bool bad = false;
        try {
            Ndjson x([](auto) {});
            x.feed(std::string(1048577, 'x'));
        } catch (...) {
            bad = true;
        }
        CHECK(bad);
        bad = false;
        try {
            Ndjson x([](auto) {});
            x.feed("{\"type\":");
            x.finish();
        } catch (...) {
            bad = true;
        }
        CHECK(bad);
        Game g;
        auto full =
            R"({"type":"gameFull","id":"abc12345","variant":{"key":"standard"},"initialFen":"startpos","white":{"id":"me","name":"Me"},"black":{"id":"you","name":"You"},"state":{"moves":"e2e4 e7e5","wtime":899000,"btime":898000,"status":"started"}})";
        CHECK(g.reconcile(full, 1000));
        CHECK(g.moves.size() == 2 && g.board.white());
        CHECK(!g.reconcile(full, 2000));
        CHECK(g.moves.size() == 2);
        CHECK(g.reconcile(
            R"({"type":"gameState","moves":"e2e4 e7e5 g1f3","wtime":898000,"btime":898000,"status":"started"})",
            2100));
        CHECK(g.last_animation && g.last_animation->uci() == "g1f3");
        CHECK(!g.reconcile(R"({"type":"gameState","moves":"e2e4","status":"started"})", 2200));
        CHECK(g.moves.size() == 3);
        auto previous = g.board.fen();
        bad = false;
        try {
            g.reconcile(R"({"type":"gameState","moves":"e2e4 e7e5 g1f3 a7a4","status":"started"})",
                        2300);
        } catch (...) {
            bad = true;
        }
        CHECK(bad && g.board.fen() == previous);
        CHECK(!g.reconcile(R"({"type":"chatLine","text":"anything"})", 2400));
        g.reconcile(
            R"({"type":"gameState","moves":"e2e4 e7e5 g1f3","status":"resign","winner":"white","wtime":898000,"btime":898000})",
            2500);
        CHECK(!g.live() && !g.clock.running);
        bad = false;
        try {
            g.reconcile(
                R"({"type":"gameFull","id":"other","variant":{"key":"standard"},"state":{"moves":""}})",
                2600);
        } catch (...) {
            bad = true;
        }
        CHECK(bad);
        bad = false;
        try {
            Game malformed;
            malformed.reconcile(
                R"({"type":"gameFull","id":"abc12345","variant":{"key":"standard"},"state":{"moves":null}})",
                2700);
        } catch (...) {
            bad = true;
        }
        CHECK(bad);
        Events events;
        events.consume(R"({"type":"gameStart","game":{"id":"abc12345","color":"white"}})");
        events.consume(R"({"type":"gameStart","game":{"id":"abc12345"}})");
        CHECK(events.games.size() == 1);
        events.consume(
            R"({"type":"challenge","challenge":{"id":"xyz12345","challenger":{"name":"Other"},"destUser":{"id":"me"},"variant":{"key":"standard"},"speed":"rapid","status":"created"}})");
        CHECK(events.challenges.size() == 1);
        events.consume(R"({"type":"challengeCanceled","challenge":{"id":"xyz12345"}})");
        CHECK(events.challenges.empty());
        events.consume(R"({"type":"gameFinish","game":{"id":"abc12345"}})");
        CHECK(events.games.empty());
        CHECK(urlencode("a b/&?=") == "a%20b%2F%26%3F%3D");
        CHECK(form({{"clock.limit", "900"}, {"name", "a b"}}) == "clock.limit=900&name=a%20b");
        std::string path = "/tmp/machess-token-" + std::to_string(getpid());
        {
            std::ofstream f(path);
            f << "test_token\n";
        }
        chmod(path.c_str(), 0644);
        bad = false;
        try {
            read_token(path);
        } catch (...) {
            bad = true;
        }
        CHECK(bad);
        chmod(path.c_str(), 0600);
        CHECK(read_token(path) == "test_token");
        unlink(path.c_str());
        std::cout << "protocol: chunked/blank NDJSON, atomic authoritative reconciliation, event "
                     "lifecycle, encoding, private token OK\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
