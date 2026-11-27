#include "protocol.hpp"
#include <algorithm>
#include <fcntl.h>
#include <sstream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
namespace machess {
Json::Json(const std::string &text) {
    parser_ = json_parser_new();
    GError *error = nullptr;
    if (!json_parser_load_from_data(parser_, text.data(), text.size(), &error)) {
        if (error)
            g_error_free(error);
        g_object_unref(parser_);
        parser_ = nullptr;
        throw std::runtime_error("Некорректный JSON сервера");
    }
    node_ = json_parser_get_root(parser_);
    if (!node_ || !JSON_NODE_HOLDS_OBJECT(node_)) {
        g_object_unref(parser_);
        parser_ = nullptr;
        throw std::runtime_error("Ожидался объект JSON");
    }
}
Json Json::get(const char *k) const {
    if (!node_ || !JSON_NODE_HOLDS_OBJECT(node_))
        return Json(static_cast<JsonNode *>(nullptr));
    auto obj = json_node_get_object(node_);
    return Json(json_object_has_member(obj, k) ? json_object_get_member(obj, k) : nullptr);
}
bool Json::has(const char *k) const {
    return get(k).node_ != nullptr;
}
bool Json::is_string(const char *k) const {
    auto j = get(k);
    return j.node_ && JSON_NODE_HOLDS_VALUE(j.node_) &&
           json_node_get_value_type(j.node_) == G_TYPE_STRING;
}
std::string Json::str(const char *k, const std::string &fallback) const {
    auto j = get(k);
    return j.node_ && json_node_get_value_type(j.node_) == G_TYPE_STRING
               ? json_node_get_string(j.node_)
               : fallback;
}
int64_t Json::number(const char *k, int64_t f) const {
    auto j = get(k);
    if (!j.node_)
        return f;
    auto t = json_node_get_value_type(j.node_);
    return t == G_TYPE_INT64 || t == G_TYPE_DOUBLE ? json_node_get_int(j.node_) : f;
}
bool Json::boolean(const char *k, bool f) const {
    auto j = get(k);
    return j.node_ && json_node_get_value_type(j.node_) == G_TYPE_BOOLEAN
               ? json_node_get_boolean(j.node_)
               : f;
}
std::vector<Json> Json::array(const char *k) const {
    std::vector<Json> a;
    auto j = get(k);
    if (j.node_ && JSON_NODE_HOLDS_ARRAY(j.node_)) {
        auto arr = json_node_get_array(j.node_);
        for (guint i = 0; i < json_array_get_length(arr); i++)
            a.push_back(Json(json_array_get_element(arr, i)));
    }
    return a;
}
void Ndjson::feed(const std::string &bytes) {
    for (char c : bytes) {
        if (c == '\n') {
            if (!buffer_.empty() && buffer_.back() == '\r')
                buffer_.pop_back();
            if (buffer_.find_first_not_of(" \t\r") != std::string::npos) {
                Json check(buffer_);
                line_(buffer_);
            }
            buffer_.clear();
        } else {
            buffer_ += c;
            if (buffer_.size() > 1048576)
                throw std::runtime_error("Слишком длинная строка потока");
        }
    }
}
void Ndjson::finish() {
    if (buffer_.find_first_not_of(" \t\r") != std::string::npos) {
        Json check(buffer_);
        line_(buffer_);
    }
    buffer_.clear();
}
bool Game::reconcile(const std::string &line, int64_t now) {
    Json j(line);
    auto type = j.str("type");
    last_animation.reset();
    if (type != "gameFull" && type != "gameState")
        return false;
    bool full = type == "gameFull";
    if (full && (!valid_id(j.str("id")) || (!id.empty() && j.str("id") != id)))
        throw std::runtime_error("Другой идентификатор партии");
    if (!full && !loaded)
        throw std::runtime_error("Нет начального состояния партии");
    if (full) {
        auto v = j.get("variant").str("key");
        if (v != "standard" && v != "fromPosition")
            throw std::runtime_error("Поддерживаются обычные шахматы");
    }
    auto s = full ? j.get("state") : Json(line);
    if (!s.is_string("moves"))
        throw std::runtime_error("Нет списка ходов");
    std::istringstream in(s.str("moves"));
    std::vector<std::string> next;
    std::string u;
    while (in >> u) {
        if (next.size() >= 4096)
            throw std::runtime_error("Слишком длинная партия");
        next.push_back(u);
    }
    if (!full &&
        (next.size() < moves.size() || !std::equal(moves.begin(), moves.end(), next.begin())))
        return false;
    auto fen = full ? j.str("initialFen", "startpos") : initial_fen;
    Board candidate = !full ? board : (fen == "startpos" ? Board() : Board::from_fen(fen));
    std::vector<std::string> notation = !full ? sans : std::vector<std::string>{};
    std::optional<Move> last;
    for (size_t i = full ? 0 : moves.size(); i < next.size(); i++) {
        const auto &move = next[i];
        auto m = candidate.find(move);
        if (!m)
            throw std::runtime_error("Нелегальный ход сервера; нужна синхронизация");
        notation.push_back(candidate.san(*m));
        candidate.play(*m);
        last = m;
    }
    bool changed = next != moves || !loaded;
    if (loaded && next.size() == moves.size() + 1 &&
        std::equal(moves.begin(), moves.end(), next.begin()))
        last_animation = last;
    board = std::move(candidate);
    moves = std::move(next);
    sans = std::move(notation);
    initial_fen = fen;
    status = s.str("status", status);
    winner = s.str("winner");
    white_draw = s.boolean("wdraw");
    black_draw = s.boolean("bdraw");
    if (full) {
        id = j.str("id");
        auto w = j.get("white"), b = j.get("black");
        white_id = w.str("id");
        black_id = b.str("id");
        white_name = w.str("name", "Белые");
        black_name = b.str("name", "Чёрные");
    }
    loaded = true;
    clock.set(s.number("wtime", clock.white_ms), s.number("btime", clock.black_ms), board.white(),
              now, live() && !moves.empty() && s.has("wtime"));
    return changed;
}
bool valid_id(const std::string &s) {
    return !s.empty() && s.size() <= 64 && std::all_of(s.begin(), s.end(), [](unsigned char c) {
        return std::isalnum(c) || c == '_' || c == '-';
    });
}
void Events::consume(const std::string &line) {
    Json j(line);
    auto t = j.str("type");
    notification.clear();
    if (t == "gameStart" || t == "gameFinish") {
        auto g = j.get("game");
        auto id = g.str("id");
        if (!valid_id(id))
            return;
        if (t == "gameFinish")
            games.erase(id);
        else
            games[id] = {id, g.get("opponent").str("username"), g.str("color")};
    } else if (t == "challenge") {
        auto c = j.get("challenge");
        auto id = c.str("id");
        if (valid_id(id))
            challenges[id] = {id, c.get("challenger").str("name"), c.get("destUser").str("id"),
                              c.str("speed"), c.get("variant").str("key")};
    } else if (t == "challengeCanceled" || t == "challengeDeclined") {
        auto id = j.get("challenge").str("id");
        challenges.erase(id);
        notification = t == "challengeCanceled" ? "Вызов отменён" : "Вызов отклонён";
    }
}
std::string urlencode(const std::string &value) {
    constexpr char hex[] = "0123456789ABCDEF";
    std::string out;
    for (unsigned char c : value) {
        if ((c >= 'A' && c <= 'Z') || (c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') ||
            c == '-' || c == '_' || c == '.' || c == '~')
            out += c;
        else {
            out += '%';
            out += hex[c >> 4];
            out += hex[c & 15];
        }
    }
    return out;
}
std::string form(const std::vector<std::pair<std::string, std::string>> &fields) {
    std::string out;
    for (auto &f : fields) {
        if (!out.empty())
            out += '&';
        out += urlencode(f.first) + '=' + urlencode(f.second);
    }
    return out;
}
std::string read_token(const std::string &path) {
    int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC | O_NOFOLLOW | O_NONBLOCK);
    if (fd < 0)
        throw std::runtime_error("Не удалось открыть файл токена");
    struct stat s {};
    if (fstat(fd, &s) < 0 || !S_ISREG(s.st_mode) || s.st_uid != getuid() ||
        (s.st_mode & 077) != 0 || s.st_size < 1 || s.st_size > 4096) {
        close(fd);
        throw std::runtime_error("Токен: нужен личный файл с правами 0600");
    }
    std::string out;
    char buf[1024];
    ssize_t n;
    while ((n = read(fd, buf, sizeof(buf))) > 0) {
        out.append(buf, n);
        if (out.size() > 4096)
            break;
    }
    close(fd);
    while (!out.empty() && (out.back() == '\n' || out.back() == '\r'))
        out.pop_back();
    if (n < 0 || out.empty() || out.size() > 4096 ||
        !std::all_of(out.begin(), out.end(),
                     [](unsigned char c) { return std::isalnum(c) || c == '_'; }))
        throw std::runtime_error("Некорректный файл токена");
    return out;
}
} // namespace machess
