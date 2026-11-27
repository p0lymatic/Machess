#include "http.hpp"
#include <iostream>
#include <stdexcept>
#include <thread>
using namespace machess;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x))                                                                                  \
            throw std::runtime_error(#x);                                                          \
    } while (0)
int main(int argc, char **argv) {
    try {
        CHECK(argc == 2);
        Http http(argv[1]);
        bool done = false;
        Response result;
        http.start({"POST", "/echo", form({{"name", "a b/&"}}), "fixture", false}, {},
                   [&](Response r) {
                       result = r;
                       done = true;
                   });
        auto wait = [&] {
            auto end = monotonic_ms() + 4000;
            while (!done && monotonic_ms() < end) {
                http.pump();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            CHECK(done);
        };
        wait();
        CHECK(result.status == 200 && result.body == "name=a%20b%2F%26");
        done = false;
        int calls = 0;
        auto id = http.start({"GET", "/slow", "", "", true}, {}, [&](Response r) {
            CHECK(r.cancelled);
            calls++;
            done = true;
        });
        http.pump();
        http.cancel(id);
        wait();
        http.cancel(id);
        CHECK(calls == 1);
        done = false;
        std::vector<std::string> lines;
        Ndjson nd([&](auto line) { lines.push_back(Json(line).str("type")); });
        http.start(
            {"GET", "/stream", "", "", true}, [&](auto s) { nd.feed(s); },
            [&](Response r) {
                CHECK(r.status == 200);
                nd.finish();
                done = true;
            });
        wait();
        CHECK(lines.size() == 2 && lines[1] == "gameFinish");
        done = false;
        http.start({"GET", "/large", "", "", false}, {}, [&](Response r) {
            result = r;
            done = true;
        });
        wait();
        CHECK(!result.ok() && !result.error.empty() && result.body.size() <= 4194304);
        done = false;
        http.start({"GET", "/rate", "", "", false}, {}, [&](Response r) {
            result = r;
            done = true;
        });
        wait();
        CHECK(result.status == 429 && result.retry_after == 65);
        CHECK(http.cooldown_remaining() > 60000);
        std::cout << "http: real curl multi localhost POST encoding, fragmented stream, "
                     "cancellation once, Retry-After OK\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
