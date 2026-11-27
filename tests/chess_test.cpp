#include "chess.hpp"
#include <cstdint>
#include <iostream>
#include <stdexcept>
using namespace machess;
#define CHECK(x)                                                                                   \
    do {                                                                                           \
        if (!(x))                                                                                  \
            throw std::runtime_error(#x);                                                          \
    } while (0)
static uint64_t perft(const Board &b, int d) {
    if (!d)
        return 1;
    uint64_t n = 0;
    for (auto m : b.legal()) {
        auto c = b;
        c.play(m);
        n += perft(c, d - 1);
    }
    return n;
}
int main() {
    try {
        Board b;
        CHECK(b.legal().size() == 20);
        CHECK(perft(b, 3) == 8902);
        CHECK(perft(b, 4) == 197281);
        CHECK(!b.play_uci("e2e5"));
        CHECK(b.play_uci("e2e4"));
        CHECK(!b.play_uci("d2d4"));
        CHECK(b.play_uci("a7a6"));
        CHECK(b.play_uci("e4e5"));
        CHECK(b.play_uci("d7d5"));
        CHECK(b.play_uci("e5d6"));
        CHECK(b.at(square("d5")) == '.');
        b = Board::from_fen("r3k2r/p1ppqpb1/bn2pnp1/3PN3/1p2P3/2N2Q1p/PPPBBPPP/R3K2R w KQkq - 0 1");
        CHECK(perft(b, 3) == 97862);
        CHECK(b.play_uci("e1g1"));
        CHECK(b.at(square("f1")) == 'R');
        b = Board::from_fen("4k3/8/8/8/8/8/4r3/4K2R w K - 0 1");
        CHECK(!b.play_uci("e1g1")); // cannot castle out of check
        b = Board::from_fen("4k3/8/8/r4pPK/8/8/8/8 w - f6 0 1");
        CHECK(!b.play_uci("g5f6")); // en passant must not expose king
        b = Board::from_fen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
        CHECK(!b.play_uci("a7a8"));
        CHECK(b.play_uci("a7a8n"));
        CHECK(b.at(56) == 'N');
        b = Board();
        for (auto u : {"f2f3", "e7e5", "g2g4", "d8h4"})
            CHECK(b.play_uci(u));
        CHECK(b.in_check(true));
        CHECK(b.outcome() == "Мат");
        b = Board::from_fen("7k/5K2/6Q1/8/8/8/8/8 b - - 0 1");
        CHECK(b.outcome() == "Пат");
        b = Board();
        for (int i = 0; i < 2; i++)
            for (auto u : {"g1f3", "g8f6", "f3g1", "f6g8"})
                CHECK(b.play_uci(u));
        CHECK(b.claimable_draw());
        CHECK(Board::from_fen("7k/8/8/8/8/8/8/K7 w - - 100 51").claimable_draw());
        CHECK(Board::from_fen("7k/8/8/8/8/8/8/KB6 w - - 0 1").outcome() == "Ничья");
        bool rejected = false;
        try {
            Board::from_fen("bad");
        } catch (...) {
            rejected = true;
        }
        CHECK(rejected);
        b = Board();
        CHECK(b.san(*b.find("g1f3")) == "Nf3");
        CHECK(b.fen().find(" w KQkq - 0 1") != std::string::npos);
        std::cout
            << "chess: perft 197281 / 97862, castling, en passant, promotion, mate, draws OK\n";
    } catch (const std::exception &e) {
        std::cerr << e.what() << '\n';
        return 1;
    }
}
