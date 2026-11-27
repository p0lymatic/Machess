#include "client.hpp"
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
        Client client(argv[1]);
        CHECK(!client.game_action("resign"));
        client.connect("fixture_token");
        auto wait = [&](auto predicate, int ms = 5000) {
            auto end = monotonic_ms() + ms;
            while (!predicate() && monotonic_ms() < end) {
                client.tick();
                std::this_thread::sleep_for(std::chrono::milliseconds(5));
            }
            CHECK(predicate());
        };
        wait([&] { return client.authenticated && client.events.games.size() == 1; });
        CHECK(client.account_id == "me");
        client.open_game("abc12345");
        wait([&] { return client.game_ready; });
        CHECK(client.game.moves.empty());
        CHECK(!client.game_action("abort"));
        CHECK(client.submit("e2e4"));
        CHECK(!client.submit("d2d4"));
        CHECK(client.game.moves.empty()); // no optimistic board commit
        wait([&] { return client.game.moves.size() == 1 && client.pending_move.empty(); });
        CHECK(client.game.board.at(square("e4")) == 'P');
        CHECK(!client.submit("d7d5")); // opponent's turn
        wait([&] { return client.game_ready && client.game.moves.size() == 2; },
             7000); // dropped stream reopens with authoritative full snapshot
        CHECK(client.game.board.white());
        CHECK(client.submit("g1f3"));
        wait([&] { return client.pending_move.empty(); });
        CHECK(client.game.moves.size() == 2); // rejection leaves board intact
        CHECK(client.challenge("Other"));
        wait([&] { return !client.busy(); });
        CHECK(client.outgoing_challenge == "xyz12345");
        client.cancel_challenge();
        wait([&] { return !client.busy(); });
        CHECK(client.outgoing_challenge.empty());
        CHECK(client.game_action("draw/yes"));
        wait([&] { return !client.busy(); });
        CHECK(client.game.live());
        CHECK(client.game_action("resign"));
        wait([&] { return !client.busy(); });
        wait([&] { return !client.game.live(); });
        CHECK(!client.game.clock.running && !client.submit("g1f3"));
        client.logout();
        CHECK(!client.authenticated && !client.game_ready && client.pending_move.empty());
        for (int i = 0; i < 10; i++)
            client.tick();
        CHECK(!client.authenticated);
        std::cout << "client: account/events, active games, authoritative move, wrong-turn guard, "
                     "reconnect full resync, rejected move, challenge/cancel, draw/resign terminal "
                     "state, logout OK\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
