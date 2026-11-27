#include "chess.hpp"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <sstream>
#include <stdexcept>
namespace machess {
namespace {
bool iswhite(char p) {
    return p >= 'A' && p <= 'Z';
}
char type(char p) {
    return std::tolower(static_cast<unsigned char>(p));
}
bool inside(int x, int y) {
    return x >= 0 && x < 8 && y >= 0 && y < 8;
}
} // namespace
int square(const std::string &s) {
    return s.size() == 2 && s[0] >= 'a' && s[0] <= 'h' && s[1] >= '1' && s[1] <= '8'
               ? (s[1] - '1') * 8 + s[0] - 'a'
               : -1;
}
std::string coord(int s) {
    if (s < 0 || s > 63)
        return "-";
    return std::string{char('a' + s % 8), char('1' + s / 8)};
}
std::string Move::uci() const {
    return coord(from) + coord(to) + (promotion ? std::string(1, promotion) : "");
}
Board::Board() {
    const std::string back = "RNBQKBNR";
    cells_.fill('.');
    for (int x = 0; x < 8; x++) {
        cells_[x] = back[x];
        cells_[8 + x] = 'P';
        cells_[48 + x] = 'p';
        cells_[56 + x] = type(back[x]);
    }
    history_.push_back(key());
}
Board Board::from_fen(const std::string &fen) {
    Board b;
    b.cells_.fill('.');
    b.history_.clear();
    std::istringstream in(fen);
    std::string placement, turn, rights, ep, extra;
    if (!(in >> placement >> turn >> rights >> ep >> b.half_ >> b.full_) || (in >> extra) ||
        b.half_ < 0 || b.full_ < 1)
        throw std::runtime_error("Invalid FEN");
    int y = 7, x = 0, kings[2] = {0, 0};
    for (char c : placement) {
        if (c == '/') {
            if (x != 8 || y == 0)
                throw std::runtime_error("Invalid FEN ranks");
            y--;
            x = 0;
        } else if (c >= '1' && c <= '8') {
            x += c - '0';
            if (x > 8)
                throw std::runtime_error("Invalid FEN files");
        } else {
            if (x >= 8 || std::string("prnbqkPRNBQK").find(c) == std::string::npos)
                throw std::runtime_error("Invalid FEN piece");
            if (type(c) == 'p' && (y == 0 || y == 7))
                throw std::runtime_error("Invalid FEN pawn");
            if (type(c) == 'k')
                kings[iswhite(c)]++;
            b.cells_[y * 8 + x++] = c;
        }
    }
    if (x != 8 || y != 0 || kings[0] != 1 || kings[1] != 1 || (turn != "w" && turn != "b"))
        throw std::runtime_error("Invalid FEN position");
    b.white_ = turn == "w";
    b.rights_ = 0;
    if (rights != "-")
        for (char c : rights) {
            auto p = std::string("KQkq").find(c);
            if (p == std::string::npos)
                throw std::runtime_error("Invalid FEN rights");
            b.rights_ |= 1 << p;
        }
    b.ep_ = square(ep);
    if (ep != "-" && (b.ep_ < 0 || (b.ep_ / 8 != (b.white_ ? 5 : 2))))
        throw std::runtime_error("Invalid FEN ep");
    if (b.in_check(!b.white_))
        throw std::runtime_error("Invalid FEN previous king in check");
    b.history_.push_back(b.key());
    return b;
}
bool Board::attacked(int s, bool by) const {
    const int x = s % 8, y = s / 8;
    for (int dy = -1; dy <= 1; dy++)
        for (int dx = -1; dx <= 1; dx++) {
            if (!dx && !dy)
                continue;
            for (int d = 1; d < 8; d++) {
                int nx = x + dx * d, ny = y + dy * d;
                if (!inside(nx, ny))
                    break;
                char p = at(ny * 8 + nx);
                if (p == '.')
                    continue;
                if (iswhite(p) == by) {
                    char t = type(p);
                    if (t == 'q' || (t == 'b' && dx && dy) || (t == 'r' && (!dx || !dy)) ||
                        (d == 1 && t == 'k') || (d == 1 && dx && dy == (by ? -1 : 1) && t == 'p'))
                        return true;
                }
                break;
            }
        }
    for (auto delta : std::array<std::pair<int, int>, 8>{
             {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}}}) {
        int nx = x + delta.first, ny = y + delta.second;
        if (inside(nx, ny) && at(ny * 8 + nx) == (by ? 'N' : 'n'))
            return true;
    }
    return false;
}
bool Board::in_check(bool w) const {
    for (int s = 0; s < 64; s++)
        if (at(s) == (w ? 'K' : 'k'))
            return attacked(s, !w);
    return true;
}
std::vector<Move> Board::pseudo() const {
    std::vector<Move> out;
    auto add = [&](int f, int t) {
        if (type(at(f)) == 'p' && (t / 8 == 0 || t / 8 == 7))
            for (char p : std::string("qrbn"))
                out.push_back({f, t, p});
        else
            out.push_back({f, t, 0});
    };
    for (int s = 0; s < 64; s++) {
        char p = at(s);
        if (p == '.' || iswhite(p) != white_)
            continue;
        int x = s % 8, y = s / 8;
        char t = type(p);
        if (t == 'p') {
            int dy = white_ ? 1 : -1;
            if (inside(x, y + dy) && at(s + 8 * dy) == '.') {
                add(s, s + 8 * dy);
                if (y == (white_ ? 1 : 6) && at(s + 16 * dy) == '.')
                    add(s, s + 16 * dy);
            }
            for (int dx : {-1, 1})
                if (inside(x + dx, y + dy)) {
                    int to = s + 8 * dy + dx;
                    char c = at(to);
                    if ((c != '.' && iswhite(c) != white_ && type(c) != 'k') ||
                        (to == ep_ && c == '.' && at(to - 8 * dy) == (white_ ? 'p' : 'P')))
                        add(s, to);
                }
            continue;
        }
        if (t == 'n') {
            for (auto d : std::array<std::pair<int, int>, 8>{
                     {{1, 2}, {2, 1}, {2, -1}, {1, -2}, {-1, -2}, {-2, -1}, {-2, 1}, {-1, 2}}}) {
                int nx = x + d.first, ny = y + d.second;
                if (!inside(nx, ny))
                    continue;
                char c = at(ny * 8 + nx);
                if (c == '.' || (iswhite(c) != white_ && type(c) != 'k'))
                    add(s, ny * 8 + nx);
            }
            continue;
        }
        for (int dy = -1; dy <= 1; dy++)
            for (int dx = -1; dx <= 1; dx++) {
                if (!dx && !dy)
                    continue;
                if (t == 'b' && (!dx || !dy))
                    continue;
                if (t == 'r' && dx && dy)
                    continue;
                for (int d = 1; d <= (t == 'k' ? 1 : 7); d++) {
                    int nx = x + dx * d, ny = y + dy * d;
                    if (!inside(nx, ny))
                        break;
                    int to = ny * 8 + nx;
                    char c = at(to);
                    if (c == '.')
                        add(s, to);
                    else {
                        if (iswhite(c) != white_ && type(c) != 'k')
                            add(s, to);
                        break;
                    }
                }
            }
        int home = white_ ? 0 : 56, shift = white_ ? 0 : 2;
        if (t == 'k' && s == home + 4 && !in_check(white_)) {
            if ((rights_ & (1 << shift)) && at(home + 7) == (white_ ? 'R' : 'r') &&
                at(home + 5) == '.' && at(home + 6) == '.' && !attacked(home + 5, !white_) &&
                !attacked(home + 6, !white_))
                add(s, home + 6);
            if ((rights_ & (2 << shift)) && at(home) == (white_ ? 'R' : 'r') &&
                at(home + 1) == '.' && at(home + 2) == '.' && at(home + 3) == '.' &&
                !attacked(home + 3, !white_) && !attacked(home + 2, !white_))
                add(s, home + 2);
        }
    }
    return out;
}
void Board::apply(Move m) {
    char p = at(m.from), captured = at(m.to);
    int oldep = ep_;
    ep_ = -1;
    half_ = (type(p) == 'p' || captured != '.') ? 0 : half_ + 1;
    if (type(p) == 'p') {
        if (m.to == oldep && captured == '.')
            cells_[m.to + (white_ ? -8 : 8)] = '.';
        if (std::abs(m.to - m.from) == 16)
            ep_ = (m.to + m.from) / 2;
    }
    if (type(p) == 'k') {
        rights_ &= white_ ? 12 : 3;
        if (std::abs(m.to - m.from) == 2) {
            int rf = m.to > m.from ? m.from + 3 : m.from - 4,
                rt = m.to > m.from ? m.from + 1 : m.from - 1;
            cells_[rt] = cells_[rf];
            cells_[rf] = '.';
        }
    }
    for (auto v : std::array<std::pair<int, int>, 4>{{{7, 1}, {0, 2}, {63, 4}, {56, 8}}})
        if (m.from == v.first || m.to == v.first)
            rights_ &= ~v.second;
    cells_[m.from] = '.';
    cells_[m.to] = m.promotion ? (white_ ? std::toupper(m.promotion) : m.promotion) : p;
    if (!white_)
        full_++;
    white_ = !white_;
}
std::vector<Move> Board::legal() const {
    std::vector<Move> out;
    for (auto m : pseudo()) {
        Board c = *this;
        c.apply(m);
        if (!c.in_check(white_))
            out.push_back(m);
    }
    return out;
}
std::optional<Move> Board::find(const std::string &u) const {
    for (auto m : legal())
        if (m.uci() == u)
            return m;
    return {};
}
bool Board::play(Move m) {
    auto a = legal();
    if (std::find(a.begin(), a.end(), m) == a.end())
        return false;
    apply(m);
    history_.push_back(key());
    return true;
}
bool Board::play_uci(const std::string &u) {
    auto m = find(u);
    return m && play(*m);
}
std::string Board::fen() const {
    std::ostringstream out;
    for (int y = 7; y >= 0; y--) {
        int empty = 0;
        for (int x = 0; x < 8; x++) {
            char c = at(y * 8 + x);
            if (c == '.') {
                empty++;
                continue;
            }
            if (empty) {
                out << empty;
                empty = 0;
            }
            out << c;
        }
        if (empty)
            out << empty;
        if (y)
            out << '/';
    }
    out << (white_ ? " w " : " b ");
    if (!rights_)
        out << '-';
    else
        for (int i = 0; i < 4; i++)
            if (rights_ & (1 << i))
                out << "KQkq"[i];
    out << ' ' << coord(ep_) << ' ' << half_ << ' ' << full_;
    return out.str();
}
std::string Board::key() const {
    // Repetition distinguishes an en passant square only if a legal capture exists.
    auto f = fen();
    f = f.substr(0, f.find_last_of(' '));
    f = f.substr(0, f.find_last_of(' '));
    if (ep_ >= 0) {
        bool valid = false;
        for (auto m : legal())
            if (m.to == ep_ && type(at(m.from)) == 'p')
                valid = true;
        if (!valid)
            f = f.substr(0, f.find_last_of(' ') + 1) + "-";
    }
    return f;
}
std::string Board::san(Move m) const {
    auto moves = legal();
    if (std::find(moves.begin(), moves.end(), m) == moves.end())
        return "";
    char t = type(at(m.from));
    std::string s;
    if (t == 'k' && std::abs(m.to - m.from) == 2)
        s = m.to > m.from ? "O-O" : "O-O-O";
    else {
        bool capture = at(m.to) != '.' || (t == 'p' && m.to == ep_);
        if (t != 'p') {
            s += std::toupper(t);
            bool samefile = false, samerank = false, other = false;
            for (auto a : moves)
                if (a.from != m.from && a.to == m.to && type(at(a.from)) == t) {
                    other = true;
                    samefile |= a.from % 8 == m.from % 8;
                    samerank |= a.from / 8 == m.from / 8;
                }
            if (other) {
                if (!samefile)
                    s += coord(m.from)[0];
                else if (!samerank)
                    s += coord(m.from)[1];
                else
                    s += coord(m.from);
            }
        } else if (capture)
            s += coord(m.from)[0];
        if (capture)
            s += 'x';
        s += coord(m.to);
        if (m.promotion) {
            s += '=';
            s += std::toupper(m.promotion);
        }
    }
    Board c = *this;
    c.apply(m);
    if (c.in_check(c.white_))
        s += c.legal().empty() ? '#' : '+';
    return s;
}
bool Board::insufficient() const {
    int minors = 0, bishopcolor = -1;
    bool bishops = true;
    for (int s = 0; s < 64; s++) {
        char t = type(at(s));
        if (t == '.' || t == 'k')
            continue;
        if (t != 'b' && t != 'n')
            return false;
        minors++;
        if (t != 'b')
            bishops = false;
        else {
            int c = (s / 8 + s % 8) % 2;
            if (bishopcolor >= 0 && bishopcolor != c)
                bishops = false;
            bishopcolor = c;
        }
    }
    return minors <= 1 || bishops;
}
bool Board::claimable_draw() const {
    return half_ >= 100 || std::count(history_.begin(), history_.end(), key()) >= 3;
}
std::string Board::outcome() const {
    if (legal().empty())
        return in_check(white_) ? "Мат" : "Пат";
    if (insufficient() || half_ >= 150 || std::count(history_.begin(), history_.end(), key()) >= 5)
        return "Ничья";
    return "";
}
} // namespace machess
