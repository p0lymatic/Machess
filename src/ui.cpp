#include "ui.hpp"
#include <gdk/gdkkeysyms.h>
#include <librsvg/rsvg.h>
#ifdef HAVE_HILDON
#include <hildon/hildon.h>
#endif
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <stdexcept>
namespace machess {
namespace {
void color(cairo_t *cr, const std::string &hex, double alpha = 1) {
    unsigned v = std::stoul(hex.substr(1), nullptr, 16);
    cairo_set_source_rgba(cr, ((v >> 16) & 255) / 255., ((v >> 8) & 255) / 255., (v & 255) / 255.,
                          alpha);
}
void rect(cairo_t *cr, double x, double y, double w, double h, const std::string &c,
          double alpha = 1) {
    color(cr, c, alpha);
    cairo_rectangle(cr, x, y, w, h);
    cairo_fill(cr);
}
std::string clock_text(int64_t ms) {
    int sec = (ms + 999) / 1000;
    std::ostringstream s;
    s << sec / 60 << ':' << std::setfill('0') << std::setw(2) << sec % 60;
    return s.str();
}
GtkWidget *label(const std::string &s) {
    auto w = gtk_label_new(s.c_str());
    gtk_misc_set_alignment(GTK_MISC(w), 0, .5);
    return w;
}
GtkWidget *find_control(GtkWidget *root, const std::string &name) {
    if (name == gtk_widget_get_name(root) ||
        (GTK_IS_BUTTON(root) && gtk_button_get_label(GTK_BUTTON(root)) &&
         name == gtk_button_get_label(GTK_BUTTON(root))))
        return root;
    if (!GTK_IS_CONTAINER(root))
        return nullptr;
    auto children = gtk_container_get_children(GTK_CONTAINER(root));
    GtkWidget *found = nullptr;
    for (auto c = children; c && !found; c = c->next)
        found = find_control(GTK_WIDGET(c->data), name);
    g_list_free(children);
    return found;
}
void pack(GtkWidget *box, GtkWidget *w, bool expand = false) {
    gtk_box_pack_start(GTK_BOX(box), w, expand, expand, 0);
}
} // namespace
GtkWidget *App::action(const char *name, std::function<void()> callback) {
    auto w = gtk_button_new_with_label(name);
    gtk_widget_set_size_request(w, -1, 42);
    auto f = new std::function<void()>(std::move(callback));
    g_signal_connect_data(
        w, "clicked", G_CALLBACK(+[](GtkButton *, gpointer p) {
            auto f = *static_cast<std::function<void()> *>(p);
            f();
        }),
        f, +[](gpointer p, GClosure *) { delete static_cast<std::function<void()> *>(p); },
        GConnectFlags(0));
    return w;
}
App::App(bool smoke, std::string screenshots, std::string token_file)
    : smoke_(smoke), screenshot_dir_(std::move(screenshots)) {
    config_path_ = std::string(g_get_user_config_dir()) + "/machess/appearance.ini";
    config_ = Config::load(config_path_);
    std::string base = MACHESS_DATA_DIR;
    if (!g_file_test((base + "/pieces/classic-wp.svg").c_str(), G_FILE_TEST_EXISTS))
        base = MACHESS_SOURCE_DATA_DIR;
    for (auto set : {"classic", "geometric", "minimal"})
        for (char p : std::string("PNBRQKpnbrqk")) {
            std::string key =
                std::string(set) + "-" + (std::isupper(p) ? "w" : "b") + char(std::tolower(p));
            GError *error = nullptr;
            auto handle =
                rsvg_handle_new_from_file((base + "/pieces/" + key + ".svg").c_str(), &error);
            if (!handle) {
                if (error)
                    g_error_free(error);
                throw std::runtime_error("Не найдены SVG-фигуры");
            }
            auto surface = cairo_image_surface_create(CAIRO_FORMAT_ARGB32, 90, 90);
            auto cr = cairo_create(surface);
            cairo_scale(cr, 2, 2);
            bool ok = rsvg_handle_render_cairo(handle, cr);
            cairo_destroy(cr);
            g_object_unref(handle);
            if (!ok) {
                cairo_surface_destroy(surface);
                throw std::runtime_error("Не удалось отрисовать SVG");
            }
            assets_[key] = surface;
        }
#ifdef HAVE_HILDON
    window_ = hildon_window_new();
    hildon_program_add_window(hildon_program_get_instance(), HILDON_WINDOW(window_));
#else
    window_ = gtk_window_new(GTK_WINDOW_TOPLEVEL);
#endif
    gtk_window_set_title(GTK_WINDOW(window_), "Machess");
    gtk_window_set_default_size(GTK_WINDOW(window_), 800, 480);
    gtk_window_set_icon_name(GTK_WINDOW(window_), "machess");
    GdkGeometry geometry{};
    geometry.min_width = 640;
    geometry.min_height = 400;
    gtk_window_set_geometry_hints(GTK_WINDOW(window_), nullptr, &geometry, GDK_HINT_MIN_SIZE);
    auto root = gtk_vbox_new(FALSE, 0);
    gtk_container_add(GTK_CONTAINER(window_), root);
#ifndef HAVE_HILDON
    auto header = gtk_hbox_new(FALSE, 8);
    gtk_container_set_border_width(GTK_CONTAINER(header), 4);
    title_ = label("Machess · Локальная партия");
    pack(header, title_, true);
    menu_ = action("Меню", [this] { show_menu(menu_); });
    gtk_widget_set_size_request(menu_, 164, 34);
    pack(header, menu_);
    pack(root, header);
#else
    auto native_menu = hildon_app_menu_new();
    for (auto item : std::vector<std::pair<const char *, std::function<void()>>>{
             {"Локальная партия", [this] { local_game(); }},
             {"Lichess", [this] { show_lobby(); }},
             {"Оформление", [this] { show_appearance(); }},
             {"Перевернуть",
              [this] {
                  animation_.finish();
                  flipped_ = !flipped_;
                  update();
              }},
             {"Действия", [this] { show_menu(nullptr); }}})
        hildon_app_menu_append(native_menu, GTK_BUTTON(action(item.first, item.second)));
    hildon_window_set_app_menu(HILDON_WINDOW(window_), native_menu);
    gtk_widget_show_all(GTK_WIDGET(native_menu));
#endif
    canvas_ = gtk_drawing_area_new();
    gtk_widget_set_can_focus(canvas_, TRUE);
    pack(root, canvas_, true);
    gtk_widget_add_events(canvas_, GDK_BUTTON_PRESS_MASK | GDK_SCROLL_MASK | GDK_KEY_PRESS_MASK);
    g_signal_connect(canvas_, "expose-event", G_CALLBACK(expose), this);
    g_signal_connect(canvas_, "button-press-event", G_CALLBACK(button), this);
    g_signal_connect(canvas_, "key-press-event",
                     G_CALLBACK(+[](GtkWidget *, GdkEventKey *e, gpointer p) -> gboolean {
                         auto a = static_cast<App *>(p);
                         if (e->keyval == GDK_Escape) {
                             a->selected_ = -1;
                             a->animation_.finish();
                             a->update();
                             return TRUE;
                         }
                         return FALSE;
                     }),
                     this);
    g_signal_connect(canvas_, "scroll-event",
                     G_CALLBACK(+[](GtkWidget *, GdkEventScroll *e, gpointer p) -> gboolean {
                         auto a = static_cast<App *>(p);
                         a->move_scroll_ = std::max(
                             0, a->move_scroll_ + (e->direction == GDK_SCROLL_UP ? 2 : -2));
                         a->update();
                         return TRUE;
                     }),
                     this);
    g_signal_connect(window_, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer p) {
                         auto a = static_cast<App *>(p);
                         a->window_ = nullptr;
                         if (gtk_main_level())
                             gtk_main_quit();
                     }),
                     this);
    client_.on_change = [this] {
        if (online_) {
            if (client_.game.last_animation) {
                auto m = *client_.game.last_animation;
                char p = client_.game.board.at(m.to);
                if (m.promotion)
                    p = client_.game.board.white() ? 'p' : 'P';
                animation_.start(m, p, monotonic_ms(), config_.duration, config_.motion);
                last_ = m;
                client_.game.last_animation.reset();
            }
            if (!client_.pending_move.empty())
                selected_ = -1;
        }
        update();
        gtk_widget_set_tooltip_text(canvas_, online_ ? client_.message.c_str() : nullptr);
        if (lobby_status_)
            gtk_label_set_text(GTK_LABEL(lobby_status_), client_.message.c_str());
        if (lobby_) {
            std::string signature = client_.account_id + client_.outgoing_challenge;
            for (auto &kv : client_.events.games)
                signature += kv.first + kv.second.opponent;
            for (auto &kv : client_.events.challenges)
                signature += kv.first;
            if (signature != lobby_signature_) {
                lobby_signature_ = signature;
                rebuild_lobby();
            }
        }
    };
    gtk_widget_show_all(window_);
    gtk_widget_grab_focus(canvas_);
    timer_ = g_timeout_add(16, tick, this);
    if (smoke_)
        smoke_timeout_ = g_timeout_add_seconds(
            30,
            +[](gpointer p) -> gboolean {
                auto a = static_cast<App *>(p);
                a->smoke_result_ = 1;
                std::cerr << "smoke timeout\n";
                gtk_main_quit();
                return FALSE;
            },
            this);
    if (!token_file.empty()) {
        try {
            client_.connect(read_token(token_file));
        } catch (const std::exception &e) {
            report(e.what());
        }
    }
}
App::~App() {
    client_.on_change = {};
    if (timer_)
        g_source_remove(timer_);
    if (smoke_timeout_)
        g_source_remove(smoke_timeout_);
    if (window_)
        gtk_widget_destroy(window_);
    for (auto &kv : assets_)
        cairo_surface_destroy(kv.second);
}
int App::run() {
    gtk_main();
    return smoke_result_;
}
void App::text(cairo_t *cr, const std::string &s, double x, double y, double size,
               const std::string &c, double width, bool bold) {
    auto layout = pango_cairo_create_layout(cr);
    auto font = pango_font_description_copy(canvas_->style->font_desc);
    pango_font_description_set_absolute_size(font, size * PANGO_SCALE);
    pango_font_description_set_weight(font, bold ? PANGO_WEIGHT_BOLD : PANGO_WEIGHT_NORMAL);
    pango_layout_set_font_description(layout, font);
    pango_font_description_free(font);
    pango_layout_set_text(layout, s.c_str(), -1);
    if (width > 0) {
        pango_layout_set_width(layout, int(width * PANGO_SCALE));
        pango_layout_set_ellipsize(layout, PANGO_ELLIPSIZE_END);
    }
    color(cr, c);
    cairo_move_to(cr, x, y);
    pango_cairo_show_layout(cr, layout);
    g_object_unref(layout);
}
void App::piece(cairo_t *cr, char p, double x, double y, double size, double scale, double alpha) {
    std::string key = config_.pieces + "-" + (std::isupper(p) ? "w" : "b") + char(std::tolower(p));
    auto it = assets_.find(key);
    if (it == assets_.end())
        return;
    cairo_save(cr);
    cairo_translate(cr, x + size / 2, y + size / 2);
    cairo_scale(cr, size / 90 * scale, size / 90 * scale);
    cairo_set_source_surface(cr, it->second, -45, -45);
    cairo_paint_with_alpha(cr, alpha);
    cairo_restore(cr);
}
void App::draw_board(cairo_t *cr, const Board &b, double x, double y, double size, bool flip,
                     const Animation &flight, int selected, const std::optional<Move> &last) {
    double cell = size / 8;
    bool moving = flight.active(monotonic_ms());
    auto xy = [&](int sq) {
        return std::pair<double, double>{x + (flip ? 7 - sq % 8 : sq % 8) * cell,
                                         y + (flip ? sq / 8 : 7 - sq / 8) * cell};
    };
    for (int s = 0; s < 64; s++) {
        auto [px, py] = xy(s);
        bool light = (s % 8 + s / 8) % 2;
        rect(cr, px, py, cell, cell, light ? config_.light : config_.dark);
        if (config_.board == "wood") {
            cairo_save(cr);
            cairo_rectangle(cr, px, py, cell, cell);
            cairo_clip(cr);
            color(cr, light ? "#58412b" : "#ead2a8", .14);
            for (int i = 0; i < 6; i++) {
                cairo_move_to(cr, px, py + (i + .4) * cell / 6);
                cairo_curve_to(cr, px + cell * .3, py + (i + .8) * cell / 6, px + cell * .6,
                               py + (i + .1) * cell / 6, px + cell, py + (i + .5) * cell / 6);
            }
            cairo_set_line_width(cr, .7);
            cairo_stroke(cr);
            cairo_restore(cr);
        } else if (config_.board == "tournament") {
            color(cr, "#111111", .35);
            cairo_rectangle(cr, px + .7, py + .7, cell - 1.4, cell - 1.4);
            cairo_set_line_width(cr, .8);
            cairo_stroke(cr);
        }
        if ((last && (s == last->from || s == last->to)) || s == selected)
            rect(cr, px, py, cell, cell, config_.mark, s == selected ? .68 : .35);
        if (b.at(s) == (b.white() ? 'K' : 'k') && b.in_check(b.white()))
            rect(cr, px, py, cell, cell, "#c54949", .65);
    }
    if (selected >= 0)
        for (auto m : b.legal())
            if (m.from == selected) {
                auto [px, py] = xy(m.to);
                color(cr, config_.accent, .8);
                if (b.at(m.to) == '.') {
                    cairo_arc(cr, px + cell / 2, py + cell / 2, cell * .105, 0, 6.284);
                    cairo_fill(cr);
                } else {
                    cairo_arc(cr, px + cell / 2, py + cell / 2, cell * .43, 0, 6.284);
                    cairo_set_line_width(cr, 2);
                    cairo_stroke(cr);
                }
            }
    int rook_from = -1, rook_to = -1;
    if (moving && std::tolower(flight.piece) == 'k' &&
        std::abs(flight.move.to - flight.move.from) == 2) {
        rook_from = flight.move.to > flight.move.from ? flight.move.from + 3 : flight.move.from - 4;
        rook_to = flight.move.to > flight.move.from ? flight.move.from + 1 : flight.move.from - 1;
    }
    for (int s = 0; s < 64; s++)
        if (b.at(s) != '.' && !(moving && (s == flight.move.to || s == rook_to))) {
            auto [px, py] = xy(s);
            piece(cr, b.at(s), px + cell * .06, py + cell * .06, cell * .88);
        }
    if (moving) {
        auto pose = flight.sample(monotonic_ms());
        auto draw_flight = [&](int from, int to, char p, bool lift) {
            auto [sx, sy] = xy(from);
            auto [ex, ey] = xy(to);
            double px = sx + (ex - sx) * pose.p, py = sy + (ey - sy) * pose.p;
            if (lift) {
                cairo_save(cr);
                cairo_translate(cr, px + cell * .5, py + cell * .84);
                cairo_scale(cr, cell * .28 * pose.scale, cell * .07);
                cairo_arc(cr, 0, 0, 1, 0, 6.284);
                cairo_set_source_rgba(cr, 0, 0, 0, .17 * pose.shadow);
                cairo_fill(cr);
                cairo_restore(cr);
            }
            piece(cr, p, px + cell * .06, py + cell * .06 - (lift ? pose.lift * cell / 50 : 0),
                  cell * .88, lift ? pose.scale : 1);
        };
        if (rook_to >= 0)
            draw_flight(rook_from, rook_to, std::isupper(flight.piece) ? 'R' : 'r', false);
        draw_flight(flight.move.from, flight.move.to, flight.piece, true);
    }
    for (int i = 0; i < 8; i++) {
        text(cr, std::string(1, char('a' + (flip ? 7 - i : i))), x + i * cell + cell * .43,
             y + size + 2, 12, "#aaaaaa");
        text(cr, std::to_string(flip ? i + 1 : 8 - i), x - 15, y + i * cell + cell * .35, 12,
             "#aaaaaa");
    }
}
void App::draw(cairo_t *cr, int w, int h) {
    rect(cr, 0, 0, w, h, "#191919");
    double size = std::min({400., double(h - 36), double(w - 280)});
    size = std::floor(size / 8) * 8;
    cell_ = size / 8;
    bx_ = (w - size) / 2;
    by_ = (h - size) / 2 - 2;
    double left = 16, right = bx_ + size + 28, side = bx_ - 40, right_width = w - right - 16,
           top = by_ + 4;
    auto &b = board();
    bool loaded = !online_ || client_.game.loaded;
    if (loaded)
        draw_board(cr, b, bx_, by_, size, flipped_, animation_, selected_, last_);
    else {
        text(cr, "Загрузка партии…", bx_ + 24, by_ + size / 2, 22, "#cccccc", size - 48);
    }
    bool topwhite = flipped_, bottomwhite = !flipped_;
    auto player = [&](bool white, double y) {
        std::string name = online_ ? (white ? client_.game.white_name : client_.game.black_name)
                                   : (white ? "Белые" : "Чёрные");
        text(cr, white ? "БЕЛЫЕ" : "ЧЁРНЫЕ", left, y, 13, "#aaaaaa", side);
        rect(cr, left, y + 30, 38, 38, config_.accent, .18);
        text(cr, name.empty() ? "?" : name.substr(0, g_utf8_next_char(name.c_str()) - name.c_str()),
             left + 10, y + 32, 26, config_.accent, 32);
        text(cr, name, left + 48, y + 28, 22, "#eeeeee", side - 45);
        text(cr, online_ ? "Lichess" : "За устройством", left, y + 79, 16, "#aaaaaa", side);
        if (online_ && loaded)
            text(cr, clock_text(client_.game.clock.remaining(white, monotonic_ms())), left, y + 113,
                 40, b.white() == white ? config_.accent : "#eeeeee", side);
        else
            text(cr, "Без часов", left, y + 120, 23, "#dddddd", side);
    };
    player(topwhite, top);
    rect(cr, left, by_ + size * .50, side + 8, 1, "#363636");
    player(bottomwhite, by_ + size * .55);
    text(cr, "ПАРТИЯ", right, top, 13, "#aaaaaa", right_width);
    text(cr, online_ ? "Lichess" : "Локально", right, top + 27, 23, "#eeeeee", right_width);
    text(cr, online_ ? "Board API" : "Два игрока", right, top + 59, 19, "#cccccc", right_width);
    if (online_)
        text(cr, client_.game_ready ? "Синхронизировано" : "Подключение…", right, top + 89, 14,
             config_.accent, right_width);
    rect(cr, right, top + 118, right_width, 1, "#363636");
    auto &sans = notation();
    int rows = std::max(1, int((size - 225) / 31)), pairs = (sans.size() + 1) / 2;
    move_scroll_ = std::clamp(move_scroll_, 0, std::max(0, pairs - rows));
    int first = std::max(0, pairs - rows - move_scroll_);
    for (int row = 0; row < rows && first + row < pairs; row++) {
        int i = 2 * (first + row);
        double y = top + 129 + row * 31;
        text(cr, std::to_string(first + row + 1) + ".", right, y, 17, "#aaaaaa", 30);
        text(cr, sans[i], right + 32, y, 19, "#eeeeee", std::max(32., (right_width - 32) / 2));
        if (i + 1 < int(sans.size()))
            text(cr, sans[i + 1], right + right_width * .62, y, 19, "#eeeeee", right_width * .38);
    }
    rect(cr, right, by_ + size - 79, right_width, 1, "#363636");
    std::string status;
    if (!message_.empty())
        status = message_;
    else if (online_) {
        status = !client_.game.live() && loaded  ? "Партия завершена"
                 : !client_.pending_move.empty() ? "Ход отправлен"
                 : client_.game_ready
                     ? (b.white() == client_.own_white() ? "Ваш ход" : "Ход соперника")
                     : "Переподключение…";
    } else
        status = local_finished_       ? "Ничья"
                 : b.outcome().empty() ? (b.white() ? "Ход белых" : "Ход чёрных")
                                       : b.outcome();
    text(cr, status, right, by_ + size - 61, 16, config_.accent, right_width);
    if (online_ && !client_.message.empty())
        text(cr, client_.message, right, by_ + size - 32, 14, "#cccccc", right_width);
    else if (!sans.empty())
        text(cr, sans.back(), right, by_ + size - 32, 20, "#cccccc", right_width);
    if (online_ && !client_.game_ready)
        text(cr, client_.message, bx_, h - 17, 12, "#aaaaaa", size);
}
gboolean App::expose(GtkWidget *w, GdkEventExpose *, gpointer p) {
    auto a = static_cast<App *>(p);
    auto cr = gdk_cairo_create(w->window);
    a->draw(cr, w->allocation.width, w->allocation.height);
    cairo_destroy(cr);
    return FALSE;
}
gboolean App::button(GtkWidget *, GdkEventButton *e, gpointer p) {
    auto a = static_cast<App *>(p);
    if (e->button == 3) {
        a->selected_ = -1;
        a->update();
        return TRUE;
    }
    if (e->button != 1)
        return FALSE;
    gtk_widget_grab_focus(a->canvas_);
    int x = int((e->x - a->bx_) / a->cell_), y = int((e->y - a->by_) / a->cell_);
    if (e->x >= a->bx_ && e->y >= a->by_ && x >= 0 && x < 8 && y >= 0 && y < 8)
        a->click((a->flipped_ ? y : 7 - y) * 8 + (a->flipped_ ? 7 - x : x));
    else if (e->x < a->bx_ - 20)
        a->profile(e->y > a->by_ + a->cell_ * 4 ? !a->flipped_ : a->flipped_);
    return TRUE;
}
void App::click(int sq) {
    if ((online_ && !client_.can_play()) ||
        (!online_ && (local_finished_ || !local_.outcome().empty())))
        return;
    auto &b = board();
    char p = b.at(sq);
    bool own = p != '.' && bool(std::isupper(p)) == b.white();
    if (sq == selected_) {
        selected_ = -1;
        update();
        return;
    }
    if (selected_ >= 0) {
        std::vector<Move> choices;
        for (auto m : b.legal())
            if (m.from == selected_ && m.to == sq)
                choices.push_back(m);
        if (!choices.empty()) {
            Move move = choices[0];
            if (choices.size() > 1) {
                auto d = gtk_dialog_new_with_buttons("Превращение", GTK_WINDOW(window_),
                                                     GTK_DIALOG_MODAL, "Отмена",
                                                     GTK_RESPONSE_CANCEL, nullptr);
                for (auto item : std::vector<std::pair<const char *, int>>{
                         {"Ферзь", 'q'}, {"Ладья", 'r'}, {"Слон", 'b'}, {"Конь", 'n'}})
                    gtk_dialog_add_button(GTK_DIALOG(d), item.first, item.second);
                gtk_widget_show_all(d);
                int answer = gtk_dialog_run(GTK_DIALOG(d));
                gtk_widget_destroy(d);
                if (answer == GTK_RESPONSE_CANCEL || answer == GTK_RESPONSE_DELETE_EVENT)
                    return;
                move.promotion = char(answer);
            }
            handle_move(move);
            return;
        }
    }
    selected_ = own ? sq : -1;
    update();
}
void App::handle_move(Move m) {
    selected_ = -1;
    message_.clear();
    move_scroll_ = 0;
    if (online_) {
        if (!client_.submit(m.uci()))
            message_ = "Ход недоступен";
        update();
        return;
    }
    char p = local_.at(m.from);
    auto san = local_.san(m);
    if (!local_.play(m))
        return;
    local_sans_.push_back(san);
    last_ = m;
    animation_.start(m, p, monotonic_ms(), config_.duration, config_.motion);
    update();
}
void App::update() {
    if (!window_)
        return;
    if (title_)
        gtk_label_set_text(GTK_LABEL(title_),
                           online_ ? "Machess · Lichess" : "Machess · Локальная партия");
    gtk_window_set_title(GTK_WINDOW(window_),
                         online_ ? "Machess · Lichess" : "Machess · Локальная партия");
    gtk_widget_queue_draw(canvas_);
}
void App::local_game() {
    client_.close_game();
    online_ = false;
    local_ = Board();
    local_sans_.clear();
    last_.reset();
    animation_.finish();
    local_finished_ = false;
    selected_ = -1;
    message_.clear();
    move_scroll_ = 0;
    update();
}
void App::report(const std::string &s) {
    message_ = s;
    update();
}
bool App::confirm(const std::string &s) {
    auto d = gtk_message_dialog_new(GTK_WINDOW(window_), GTK_DIALOG_MODAL, GTK_MESSAGE_QUESTION,
                                    GTK_BUTTONS_NONE, "%s", s.c_str());
    gtk_dialog_add_buttons(GTK_DIALOG(d), "Отмена", GTK_RESPONSE_CANCEL, "Подтвердить",
                           GTK_RESPONSE_OK, nullptr);
    int r = gtk_dialog_run(GTK_DIALOG(d));
    gtk_widget_destroy(d);
    return r == GTK_RESPONSE_OK;
}
void App::present_panel(GtkWidget *widget) {
    gtk_widget_show_all(widget);
    if (config_.motion == "off" || !gdk_screen_is_composited(gtk_widget_get_screen(widget)))
        return;
    struct Fade {
        GWeakRef window;
        int64_t start;
    };
    auto fade = new Fade;
    g_weak_ref_init(&fade->window, G_OBJECT(widget));
    fade->start = monotonic_ms();
    gtk_window_set_opacity(GTK_WINDOW(widget), .4);
    g_timeout_add_full(
        G_PRIORITY_DEFAULT, 16,
        +[](gpointer data) -> gboolean {
            auto f = static_cast<Fade *>(data);
            auto object = g_weak_ref_get(&f->window);
            if (!object)
                return FALSE;
            double t = std::clamp(double(monotonic_ms() - f->start) / 160, 0., 1.);
            gtk_window_set_opacity(GTK_WINDOW(object), .4 + .6 * (1 - std::pow(1 - t, 3)));
            bool visible = gtk_widget_get_visible(GTK_WIDGET(object));
            g_object_unref(object);
            return visible && t < 1;
        },
        fade,
        +[](gpointer data) {
            auto f = static_cast<Fade *>(data);
            g_weak_ref_clear(&f->window);
            delete f;
        });
}
void App::show_menu(GtkWidget *anchor) {
    auto d =
        gtk_dialog_new_with_buttons("Machess", GTK_WINDOW(window_), GTK_DIALOG_DESTROY_WITH_PARENT,
                                    "Закрыть", GTK_RESPONSE_CLOSE, nullptr);
    gtk_window_set_default_size(GTK_WINDOW(d), 340, -1);
    auto box = GTK_DIALOG(d)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_box_set_spacing(GTK_BOX(box), 6);
    auto add = [&](const char *s, std::function<void()> f) {
        pack(box, action(s, [d, f] {
                 gtk_widget_destroy(d);
                 f();
             }));
    };
    add("Новая локальная партия", [this] { local_game(); });
    add("Lichess", [this] { show_lobby(); });
    add("Оформление", [this] { show_appearance(); });
    add("Перевернуть доску", [this] {
        animation_.finish();
        flipped_ = !flipped_;
        selected_ = -1;
        update();
    });
    if (online_ && client_.game.live() && client_.game_ready && client_.participant()) {
        bool incoming = client_.own_white() ? client_.game.black_draw : client_.game.white_draw;
        add(incoming ? "Принять ничью" : "Предложить ничью",
            [this] { client_.game_action("draw/yes"); });
        if (incoming)
            add("Отклонить ничью", [this] { client_.game_action("draw/no"); });
        add("Сдаться", [this] {
            if (confirm("Сдаться в этой партии?"))
                client_.game_action("resign");
        });
    } else if (!online_ && !local_finished_ && local_.claimable_draw())
        add("Заявить ничью", [this] {
            local_finished_ = true;
            update();
        });
    add("О программе", [this] {
        auto d = gtk_message_dialog_new(
            GTK_WINDOW(window_), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO, GTK_BUTTONS_CLOSE,
            "Machess 0.1\nMaemo Leste · Lichess Board API\nMIT · Фигуры Colin M. L. Burnett "
            "(BSD)\nБез гарантий. См. THIRD_PARTY.md");
        gtk_dialog_run(GTK_DIALOG(d));
        gtk_widget_destroy(d);
    });
    g_signal_connect_swapped(d, "response", G_CALLBACK(gtk_widget_destroy), d);
    present_panel(d);
    (void)anchor;
}
void App::profile(bool white) {
    auto name = online_ ? (white ? client_.game.white_name : client_.game.black_name)
                        : (white ? "Белые" : "Чёрные");
    auto d = gtk_dialog_new_with_buttons(name.c_str(), GTK_WINDOW(window_),
                                         GTK_DIALOG_DESTROY_WITH_PARENT, "Закрыть",
                                         GTK_RESPONSE_CLOSE, nullptr);
    gtk_container_set_border_width(GTK_CONTAINER(GTK_DIALOG(d)->vbox), 18);
    pack(GTK_DIALOG(d)->vbox, label(name));
    pack(GTK_DIALOG(d)->vbox, label(white ? "Белые фигуры" : "Чёрные фигуры"));
    if (online_) {
        auto id = white ? client_.game.white_id : client_.game.black_id;
        if (valid_id(id))
            pack(GTK_DIALOG(d)->vbox, action("Профиль Lichess", [this, id] {
                     GError *e = nullptr;
                     gtk_show_uri(gtk_widget_get_screen(window_),
                                  ("https://lichess.org/@/" + urlencode(id)).c_str(),
                                  GDK_CURRENT_TIME, &e);
                     if (e) {
                         g_error_free(e);
                         report("Не удалось открыть браузер");
                     }
                 }));
    }
    g_signal_connect_swapped(d, "response", G_CALLBACK(gtk_widget_destroy), d);
    present_panel(d);
}
void App::save_config() {
    try {
        config_.save(config_path_);
    } catch (const std::exception &e) {
        report(e.what());
    }
    if (preview_)
        gtk_widget_queue_draw(preview_);
    update();
}
void App::show_appearance() {
    if (appearance_) {
        gtk_window_present(GTK_WINDOW(appearance_));
        return;
    }
    animation_.finish();
    preview_board_ = Board();
    preview_animation_.finish();
    appearance_ = gtk_dialog_new_with_buttons("Оформление", GTK_WINDOW(window_),
                                              GTK_DIALOG_DESTROY_WITH_PARENT, "Готово",
                                              GTK_RESPONSE_CLOSE, nullptr);
    gtk_window_set_default_size(GTK_WINDOW(appearance_), 780, 430);
    auto content = GTK_DIALOG(appearance_)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(content), 12);
    auto row = gtk_hbox_new(FALSE, 18);
    pack(content, row, true);
    auto notebook = gtk_notebook_new();
    pack(row, notebook, true);
    auto preview_box = gtk_vbox_new(FALSE, 8);
    pack(row, preview_box);
    pack(preview_box, label("Предпросмотр"));
    preview_ = gtk_drawing_area_new();
    gtk_widget_set_size_request(preview_, 272, 290);
    pack(preview_box, preview_, true);
    g_signal_connect(preview_, "expose-event",
                     G_CALLBACK(+[](GtkWidget *w, GdkEventExpose *, gpointer p) -> gboolean {
                         auto a = static_cast<App *>(p);
                         auto cr = gdk_cairo_create(w->window);
                         rect(cr, 0, 0, w->allocation.width, w->allocation.height, "#191919");
                         double size = std::min(256, w->allocation.width - 16);
                         a->draw_board(cr, a->preview_board_, 16, 8, size, false,
                                       a->preview_animation_, -1, {});
                         cairo_destroy(cr);
                         return FALSE;
                     }),
                     this);
    pack(preview_box, action("Проверить ход", [this] {
             preview_board_ = Board();
             auto m = *preview_board_.find("e2e4");
             preview_board_.play(m);
             preview_animation_.start(m, 'P', monotonic_ms(), config_.duration, config_.motion);
             if (preview_)
                 gtk_widget_queue_draw(preview_);
         }));
    auto page = [&](const char *name) {
        auto b = gtk_vbox_new(FALSE, 14);
        gtk_container_set_border_width(GTK_CONTAINER(b), 12);
        gtk_notebook_append_page(GTK_NOTEBOOK(notebook), b, gtk_label_new(name));
        return b;
    };
    auto colors = page("Цвета");
    std::vector<GtkWidget *> swatches;
    for (auto item :
         std::vector<std::pair<const char *, std::string *>>{{"Интерфейс", &config_.accent},
                                                             {"Светлые поля", &config_.light},
                                                             {"Тёмные поля", &config_.dark},
                                                             {"Выбор и ход", &config_.mark}}) {
        auto h = gtk_hbox_new(FALSE, 12);
        pack(h, label(item.first), true);
        GdkColor c{};
        gdk_color_parse(item.second->c_str(), &c);
        auto button = gtk_color_button_new_with_color(&c);
        gtk_widget_set_size_request(button, 64, 42);
        pack(h, button);
        pack(colors, h);
        swatches.push_back(button);
        struct Binding {
            App *app;
            std::string *value;
        };
        auto binding = new Binding{this, item.second};
        g_signal_connect_data(
            button, "color-set", G_CALLBACK(+[](GtkColorButton *w, gpointer p) {
                auto b = static_cast<Binding *>(p);
                GdkColor c;
                gtk_color_button_get_color(w, &c);
                char s[8];
                snprintf(s, sizeof(s), "#%02x%02x%02x", c.red / 257, c.green / 257, c.blue / 257);
                *b->value = s;
                b->app->save_config();
            }),
            binding, +[](gpointer p, GClosure *) { delete static_cast<Binding *>(p); },
            GConnectFlags(0));
    }
    auto palettes = gtk_hbox_new(TRUE, 6);
    pack(colors, palettes);
    for (auto name : {"Олива", "Орех", "Сланец"})
        pack(palettes,
             action(name,
                    [this, name, swatches] {
                        if (std::string(name) == "Орех") {
                            config_.light = "#dfc7a1";
                            config_.dark = "#896448";
                            config_.mark = "#ddbb70";
                        } else if (std::string(name) == "Сланец") {
                            config_.light = "#c4cfd3";
                            config_.dark = "#647983";
                            config_.mark = "#b4c5a4";
                        } else {
                            config_.light = "#d6d6bd";
                            config_.dark = "#7c8765";
                            config_.mark = "#ddd785";
                        }
                        int i = 0;
                        for (auto value :
                             {config_.accent, config_.light, config_.dark, config_.mark}) {
                            GdkColor c;
                            gdk_color_parse(value.c_str(), &c);
                            gtk_color_button_set_color(GTK_COLOR_BUTTON(swatches[i++]), &c);
                        }
                        save_config();
                    }),
             true);
    auto select = [&](GtkWidget *parent, const char *title, const char *widget_name,
                      std::string *value,
                      std::vector<std::pair<std::string, std::string>> options) {
        auto h = gtk_hbox_new(FALSE, 10);
        pack(h, label(title), true);
        auto combo = gtk_combo_box_new_text();
        gtk_widget_set_name(combo, widget_name);
        int active = 0;
        for (size_t i = 0; i < options.size(); i++) {
            gtk_combo_box_append_text(GTK_COMBO_BOX(combo), options[i].second.c_str());
            if (*value == options[i].first)
                active = i;
        }
        gtk_combo_box_set_active(GTK_COMBO_BOX(combo), active);
        gtk_widget_set_size_request(combo, 200, 42);
        pack(h, combo);
        pack(parent, h);
        struct Binding {
            App *app;
            std::string *value;
            std::vector<std::pair<std::string, std::string>> options;
        };
        auto b = new Binding{this, value, std::move(options)};
        g_signal_connect_data(
            combo, "changed", G_CALLBACK(+[](GtkComboBox *w, gpointer p) {
                auto b = static_cast<Binding *>(p);
                int i = gtk_combo_box_get_active(w);
                if (i >= 0 && i < int(b->options.size())) {
                    *b->value = b->options[i].first;
                    b->app->preview_animation_.finish();
                    b->app->save_config();
                }
            }),
            b, +[](gpointer p, GClosure *) { delete static_cast<Binding *>(p); }, GConnectFlags(0));
    };
    auto styles = page("Доска и фигуры");
    select(styles, "Доска", "board-style", &config_.board,
           {{"flat", "Плоская"}, {"wood", "Древесные волокна"}, {"tournament", "Турнирная сетка"}});
    select(styles, "Фигуры", "piece-style", &config_.pieces,
           {{"classic", "Классика"}, {"geometric", "Геометрия"}, {"minimal", "Контур"}});
    auto motion = page("Движение");
    select(motion, "Анимация", "motion-style", &config_.motion,
           {{"off", "Выключена"}, {"soft", "Мягкая"}, {"expressive", "Выразительная"}});
    auto duration_row = gtk_hbox_new(FALSE, 10);
    pack(duration_row, label("Длительность"), true);
    auto duration = gtk_combo_box_new_text();
    int i = 0, active = 0;
    for (int ms : {240, 300, 320, 360}) {
        gtk_combo_box_append_text(GTK_COMBO_BOX(duration), (std::to_string(ms) + " мс").c_str());
        if (ms == config_.duration)
            active = i;
        i++;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(duration), active);
    gtk_widget_set_size_request(duration, 200, 42);
    pack(duration_row, duration);
    pack(motion, duration_row);
    g_signal_connect(
        duration, "changed", G_CALLBACK(+[](GtkComboBox *w, gpointer p) {
            auto a = static_cast<App *>(p);
            int i = gtk_combo_box_get_active(w);
            if (i >= 0 && i < 4) {
                a->config_.duration = (i == 0 ? 240 : i == 1 ? 300 : i == 2 ? 320 : 360);
                a->save_config();
            }
        }),
        this);
    g_signal_connect_swapped(appearance_, "response", G_CALLBACK(gtk_widget_destroy), appearance_);
    g_signal_connect(appearance_, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer p) {
                         auto a = static_cast<App *>(p);
                         a->preview_ = nullptr;
                         a->appearance_ = nullptr;
                         a->preview_animation_.finish();
                         a->save_config();
                     }),
                     this);
    present_panel(appearance_);
}
void App::login_file() {
    auto dialog = gtk_file_chooser_dialog_new(
        "Личный файл токена (0600)", GTK_WINDOW(lobby_ ? lobby_ : window_),
        GTK_FILE_CHOOSER_ACTION_OPEN, "Отмена", GTK_RESPONSE_CANCEL, "Открыть", GTK_RESPONSE_ACCEPT,
        nullptr);
    if (gtk_dialog_run(GTK_DIALOG(dialog)) == GTK_RESPONSE_ACCEPT) {
        gchar *filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(dialog));
        try {
            client_.connect(read_token(filename));
        } catch (const std::exception &e) {
            client_.message = e.what();
            if (lobby_status_)
                gtk_label_set_text(GTK_LABEL(lobby_status_), e.what());
        }
        g_free(filename);
    }
    gtk_widget_destroy(dialog);
}
void App::rebuild_lobby() {
    if (!lobby_box_)
        return;
    auto children = gtk_container_get_children(GTK_CONTAINER(lobby_box_));
    for (auto c = children; c; c = c->next)
        gtk_widget_destroy(GTK_WIDGET(c->data));
    g_list_free(children);
    if (client_.authenticated) {
        pack(lobby_box_, action(client_.account_name.c_str(), [this] {
                 auto d =
                     gtk_message_dialog_new(GTK_WINDOW(lobby_), GTK_DIALOG_MODAL, GTK_MESSAGE_INFO,
                                            GTK_BUTTONS_CLOSE, "%s", client_.account_name.c_str());
                 gtk_dialog_run(GTK_DIALOG(d));
                 gtk_widget_destroy(d);
             }));
        pack(lobby_box_, label("Активные партии"));
        if (client_.events.games.empty())
            pack(lobby_box_, label("Нет активных партий"));
        for (auto &kv : client_.events.games) {
            auto summary = kv.second;
            pack(lobby_box_,
                 action((summary.opponent.empty() ? summary.id : summary.opponent).c_str(),
                        [this, summary] {
                            online_ = true;
                            message_.clear();
                            selected_ = -1;
                            last_.reset();
                            animation_.finish();
                            client_.open_game(summary.id);
                            flipped_ = summary.color == "black";
                            if (lobby_)
                                gtk_widget_destroy(lobby_);
                            update();
                        }));
        }
        for (auto &kv : client_.events.challenges) {
            auto c = kv.second;
            if (c.dest == client_.account_id && c.variant == "standard" &&
                (c.speed == "rapid" || c.speed == "classical"))
                pack(lobby_box_, action(("Принять: " + c.name).c_str(),
                                        [this, c] { client_.accept_challenge(c.id); }));
        }
        auto challenge_row = gtk_hbox_new(FALSE, 8);
        auto entry = gtk_entry_new();
        gtk_widget_set_name(entry, "challenge-user");
        pack(challenge_row, entry, true);
        pack(challenge_row, action("Вызов 15+10", [this, entry] {
                 if (!client_.challenge(gtk_entry_get_text(GTK_ENTRY(entry)))) {
                     client_.message = "Проверьте имя или дождитесь запроса";
                     if (lobby_status_)
                         gtk_label_set_text(GTK_LABEL(lobby_status_), client_.message.c_str());
                 }
             }));
        pack(lobby_box_, challenge_row);
        if (!client_.outgoing_challenge.empty())
            pack(lobby_box_, action("Отменить вызов", [this] { client_.cancel_challenge(); }));
        pack(lobby_box_, action("Выйти из аккаунта", [this] {
                 if (online_)
                     local_game();
                 client_.logout();
                 rebuild_lobby();
             }));
    } else {
        pack(lobby_box_, label("Вход через личный файл токена"));
        pack(lobby_box_, action("Открыть файл токена", [this] { login_file(); }));
        pack(lobby_box_, action("Создать токен в браузере", [this] {
                 GError *e = nullptr;
                 gtk_show_uri(
                     gtk_widget_get_screen(window_),
                     "https://lichess.org/account/oauth/token/"
                     "create?description=Machess&scopes[]=board:play&scopes[]=challenge:write",
                     GDK_CURRENT_TIME, &e);
                 if (e) {
                     g_error_free(e);
                     client_.message = "Не удалось открыть браузер";
                     if (lobby_status_)
                         gtk_label_set_text(GTK_LABEL(lobby_status_), client_.message.c_str());
                 }
             }));
    }
    gtk_widget_show_all(lobby_box_);
}
void App::show_lobby() {
    if (lobby_) {
        gtk_window_present(GTK_WINDOW(lobby_));
        return;
    }
    lobby_ =
        gtk_dialog_new_with_buttons("Lichess", GTK_WINDOW(window_), GTK_DIALOG_DESTROY_WITH_PARENT,
                                    "Закрыть", GTK_RESPONSE_CLOSE, nullptr);
    gtk_window_set_default_size(GTK_WINDOW(lobby_), 500, 390);
    auto box = GTK_DIALOG(lobby_)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_set_spacing(GTK_BOX(box), 8);
    lobby_status_ = label(client_.message);
    gtk_label_set_line_wrap(GTK_LABEL(lobby_status_), TRUE);
    pack(box, lobby_status_);
    auto scrolled = gtk_scrolled_window_new(nullptr, nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scrolled), GTK_POLICY_NEVER,
                                   GTK_POLICY_AUTOMATIC);
    pack(box, scrolled, true);
    lobby_box_ = gtk_vbox_new(FALSE, 8);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(scrolled), lobby_box_);
    rebuild_lobby();
    auto actions = gtk_hbox_new(TRUE, 8);
    pack(actions,
         action("Обновить",
                [this] {
                    client_.refresh_games();
                    rebuild_lobby();
                }),
         true);
    pack(actions, action("Отменить запрос", [this] { client_.cancel_request(); }), true);
    pack(box, actions);
    g_signal_connect_swapped(lobby_, "response", G_CALLBACK(gtk_widget_destroy), lobby_);
    g_signal_connect(lobby_, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer p) {
                         auto a = static_cast<App *>(p);
                         a->lobby_ = a->lobby_box_ = a->lobby_status_ = nullptr;
                     }),
                     this);
    present_panel(lobby_);
}
gboolean App::tick(gpointer p) {
    auto a = static_cast<App *>(p);
    try {
        a->client_.tick();
        if (a->animation_.active(monotonic_ms()) || (a->online_ && monotonic_ms() % 256 < 20))
            gtk_widget_queue_draw(a->canvas_);
        if (a->preview_ && a->preview_animation_.active(monotonic_ms()))
            gtk_widget_queue_draw(a->preview_);
        // Queue the exact settled frame once; logical moves are already committed.
        if (a->animation_.enabled && !a->animation_.active(monotonic_ms())) {
            a->animation_.finish();
            gtk_widget_queue_draw(a->canvas_);
        }
        if (a->preview_ && a->preview_animation_.enabled &&
            !a->preview_animation_.active(monotonic_ms())) {
            a->preview_animation_.finish();
            gtk_widget_queue_draw(a->preview_);
        }
        if (a->smoke_)
            a->smoke_tick();
    } catch (const std::exception &e) {
        if (a->smoke_) {
            a->smoke_result_ = 1;
            std::cerr << "smoke FAIL: " << e.what() << '\n';
            gtk_main_quit();
        } else
            a->report(e.what());
    }
    return TRUE;
}
void App::capture(GtkWidget *w, const std::string &name) {
    while (gtk_events_pending())
        gtk_main_iteration();
    auto pix = gdk_pixbuf_get_from_drawable(nullptr, w->window, nullptr, 0, 0, 0, 0,
                                            w->allocation.width, w->allocation.height);
    if (!pix)
        throw std::runtime_error("Screenshot failed");
    GError *error = nullptr;
    bool ok = gdk_pixbuf_save(pix, (screenshot_dir_ + "/" + name).c_str(), "png", &error, nullptr);
    g_object_unref(pix);
    if (!ok) {
        if (error)
            g_error_free(error);
        throw std::runtime_error("Screenshot save failed");
    }
}
void App::smoke_click(const std::string &coordinate) {
    int sq = square(coordinate);
    GdkEvent *e = gdk_event_new(GDK_BUTTON_PRESS);
    e->button.window = GDK_WINDOW(g_object_ref(canvas_->window));
    e->button.send_event = TRUE;
    e->button.button = 1;
    e->button.x = bx_ + (flipped_ ? 7 - sq % 8 : sq % 8) * cell_ + cell_ / 2;
    e->button.y = by_ + (flipped_ ? sq / 8 : 7 - sq / 8) * cell_ + cell_ / 2;
    gtk_widget_event(canvas_, e);
    gdk_event_free(e);
}
void App::smoke_tick() {
    if (++smoke_wait_ < 28)
        return;
    smoke_wait_ = 0;
    auto check = [](bool value, const char *what) {
        if (!value)
            throw std::runtime_error(what);
    };
    static const char *opening[] = {"e2e4", "e7e5", "g1f3", "b8c6", "f1b5", "a7a6"};
    if (smoke_step_ == 0) {
        config_ = Config();
        local_game();
        check(window_->allocation.width == 800 && window_->allocation.height == 480,
              "window target 800x480");
        capture(window_, "native-start.png");
        std::cout << "native GTK2 content 800x480; cached SVG assets=" << assets_.size() << '\n';
    } else if (smoke_step_ >= 1 && smoke_step_ <= 6) {
        std::string u = opening[smoke_step_ - 1];
        smoke_click(u.substr(0, 2));
        check(selected_ == square(u.substr(0, 2)), "two-click selection");
        smoke_click(u.substr(2, 2));
        check(local_sans_.size() == size_t(smoke_step_), "legal move committed exactly once");
        if (smoke_step_ == 1)
            g_timeout_add(
                110,
                +[](gpointer p) -> gboolean {
                    auto a = static_cast<App *>(p);
                    a->capture(a->window_, "native-motion.png");
                    return FALSE;
                },
                this);
    } else if (smoke_step_ == 7) {
        capture(window_, "native-game.png");
        check(cell_ == 50 && bx_ == 200, "centered 400px board");
        smoke_click("b5");
        capture(window_, "native-selection.png");
        smoke_click("b5");
        check(selected_ == -1, "deselect");
        smoke_click("b5");
        smoke_click("b4");
        check(local_sans_.size() == 6, "illegal move rejected");
    } else if (smoke_step_ == 8) {
        selected_ = -1;
        animation_.finish();
        flipped_ = true;
        update();
        capture(window_, "native-flipped.png");
        flipped_ = false;
        if (menu_)
            gtk_button_clicked(GTK_BUTTON(menu_));
        else
            show_menu(nullptr);
        auto tops = gtk_window_list_toplevels();
        GtkWidget *appearance_button = nullptr;
        for (auto t = tops; t; t = t->next)
            if (GTK_IS_DIALOG(t->data)) {
                auto control = find_control(GTK_WIDGET(t->data), "Оформление");
                if (control) {
                    appearance_button = control;
                    capture(GTK_WIDGET(t->data), "native-menu.png");
                    break;
                }
            }
        g_list_free(tops);
        check(appearance_button != nullptr, "native menu appearance action");
        gtk_button_clicked(GTK_BUTTON(appearance_button));
    } else if (smoke_step_ == 9) {
        check(appearance_ != nullptr, "native appearance dialog");
        capture(appearance_, "native-appearance.png");
        auto board_combo = find_control(appearance_, "board-style"),
             piece_combo = find_control(appearance_, "piece-style");
        check(board_combo && piece_combo, "native settings controls");
        gtk_combo_box_set_active(GTK_COMBO_BOX(board_combo), 1);
        gtk_combo_box_set_active(GTK_COMBO_BOX(piece_combo), 1);
        check(config_.board == "wood" && config_.pieces == "geometric", "native settings bindings");
        check(Config::load(config_path_).pieces == "geometric", "native settings persistence");
        gtk_widget_destroy(appearance_);
        config_.pieces = "geometric";
        config_.board = "wood";
        config_.light = "#dfc7a1";
        config_.dark = "#896448";
        save_config();
        capture(window_, "native-wood.png");
    } else if (smoke_step_ == 10) {
        config_.pieces = "minimal";
        config_.board = "tournament";
        config_.light = "#c4cfd3";
        config_.dark = "#647983";
        save_config();
        capture(window_, "native-tournament.png");
        gtk_window_resize(GTK_WINDOW(window_), 680, 420);
    } else if (smoke_step_ == 11) {
        check(canvas_->allocation.width == 680, "responsive allocation");
        capture(window_, "native-resized.png");
        gtk_window_resize(GTK_WINDOW(window_), 800, 480);
        config_ = Config();
        save_config();
        local_ = Board::from_fen("4k3/P7/8/8/8/8/8/4K3 w - - 0 1");
        local_sans_.clear();
        last_.reset();
        update();
    } else if (smoke_step_ == 12) {
        g_timeout_add(
            80,
            +[](gpointer p) -> gboolean {
                auto a = static_cast<App *>(p);
                auto tops = gtk_window_list_toplevels();
                for (auto t = tops; t; t = t->next)
                    if (GTK_IS_DIALOG(t->data) &&
                        std::string(gtk_window_get_title(GTK_WINDOW(t->data))
                                        ? gtk_window_get_title(GTK_WINDOW(t->data))
                                        : "") == "Превращение")
                        gtk_dialog_response(GTK_DIALOG(t->data), 'n');
                g_list_free(tops);
                (void)a;
                return FALSE;
            },
            this);
        smoke_click("a7");
        smoke_click("a8");
        check(local_.at(56) == 'N', "native promotion picker underpromotion");
        local_game();
        smoke_click("e2");
        smoke_click("e4");
        smoke_click("e7");
        smoke_click("e5");
        check(local_sans_.size() == 2 && animation_.move.from == 52,
              "animation interruption no duplicate commit");
    } else if (smoke_step_ == 13) {
        show_lobby();
        capture(lobby_, "native-login.png");
        gtk_widget_destroy(lobby_);
        profile(true);
        auto tops = gtk_window_list_toplevels();
        bool profile_seen = false;
        for (auto t = tops; t; t = t->next)
            if (GTK_IS_DIALOG(t->data) &&
                std::string(gtk_window_get_title(GTK_WINDOW(t->data))
                                ? gtk_window_get_title(GTK_WINDOW(t->data))
                                : "") == "Белые") {
                profile_seen = true;
                capture(GTK_WIDGET(t->data), "native-profile.png");
                gtk_dialog_response(GTK_DIALOG(t->data), GTK_RESPONSE_CLOSE);
            }
        g_list_free(tops);
        check(profile_seen, "native profile dialog");
        std::cout
            << "smoke OK: native input/legal "
               "moves/selection/flip/promotion/interruption/styles/dialogs/resize/screenshots\n";
        gtk_main_quit();
    }
    smoke_step_++;
}
} // namespace machess
