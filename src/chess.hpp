#pragma once
#include <array>
#include <optional>
#include <string>
#include <vector>
namespace machess {
int square(const std::string &s);
std::string coord(int s);
struct Move {
    int from = -1, to = -1;
    char promotion = 0;
    std::string uci() const;
    bool operator==(const Move &m) const {
        return from == m.from && to == m.to && promotion == m.promotion;
    }
};
class Board {
    std::array<char, 64> cells_{};
    bool white_ = true;
    int rights_ = 15, ep_ = -1, half_ = 0, full_ = 1;
    std::vector<std::string> history_;
    void apply(Move m);
    std::vector<Move> pseudo() const;
    std::string key() const;

  public:
    Board();
    static Board from_fen(const std::string &fen);
    char at(int s) const { return s >= 0 && s < 64 ? cells_[s] : '.'; }
    bool white() const { return white_; }
    bool attacked(int s, bool by_white) const;
    bool in_check(bool white) const;
    std::vector<Move> legal() const;
    std::optional<Move> find(const std::string &uci) const;
    bool play(Move m);
    bool play_uci(const std::string &uci);
    std::string fen() const;
    std::string san(Move m) const;
    bool insufficient() const;
    bool claimable_draw() const;
    std::string outcome() const;
};
} // namespace machess
