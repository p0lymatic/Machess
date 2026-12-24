#include "ui.hpp"
#include "version.hpp"
#include <gdk/gdkkeysyms.h>
#include <librsvg/rsvg.h>
#ifdef HAVE_HILDON
#include <hildon/hildon.h>
#endif
#include <algorithm>
#include <cmath>
#include <iomanip>
#include <iostream>
#include <set>
#include <sstream>
#include <stdexcept>
#include <csignal>
#include <unistd.h>
#include <sys/stat.h>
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
App::App(bool smoke, std::string screenshots, std::string token_file,
         std::string offline_smoke, std::string smoke_state)
    : offline_smoke_(std::move(offline_smoke)), smoke_(smoke || !offline_smoke_.empty()), screenshot_dir_(std::move(screenshots)) {
    config_path_ = std::string(g_get_user_config_dir()) + "/machess/appearance.ini";
    std::string state;
    bool generated_state = false;
    if (smoke_) {
        if (smoke_state.empty()) {
            auto tmp = g_dir_make_tmp("machess-ui-XXXXXX", nullptr);
            if (!tmp) throw std::runtime_error("Не удалось создать тестовый каталог");
            smoke_state = tmp; g_free(tmp);
            generated_state = true;
        }
        state = smoke_state + "/state";
        config_path_ = smoke_state + "/appearance.ini";
    } else {
        auto xdg = g_getenv("XDG_STATE_HOME");
        state = (xdg && *xdg ? std::string(xdg) : std::string(g_get_home_dir()) + "/.local/state") + "/machess";
    }
    store_ = std::make_unique<SessionStore>(state);
    updates_smoke_session_=state+"/session.json";
    try {
        std::string fixture;
        if(smoke_ && offline_smoke_.rfind("updates",0)==0) {
            const char* endpoint=g_getenv("MACHESS_UPDATES_FIXTURE");
            if(!endpoint) throw std::runtime_error("Нужен локальный fixture обновлений");
            fixture=endpoint;
            if(offline_smoke_=="updates-none") fixture+="/none";
        }
        updater_=std::make_unique<Updater>(state+"/updates",MACHESS_PLATFORM,MACHESS_ARCH,fixture);
        if(!smoke_) updater_->startup(g_get_real_time()/G_USEC_PER_SEC);
    } catch(const std::exception& e) {updater_error_=e.what();}
    try {
        std::string fixture;
        if(smoke_ && offline_smoke_.rfind("engines",0)==0) {
            const char* endpoint=g_getenv("MACHESS_ENGINES_FIXTURE");
            if(!endpoint) throw std::runtime_error("Нужен локальный fixture движков");
            fixture=endpoint;
        }
        // Offline smoke isolates XDG_DATA_HOME; a generated --smoke-test dir must too.
        std::string directory=generated_state?smoke_state+"/data/machess/engines":std::string{};
        engine_store_=std::make_unique<EngineStore>(directory,MACHESS_ARCH,fixture);
    } catch(const std::exception& e) {engine_store_error_=e.what();}
    offline_ = std::make_unique<Offline>(*store_);
    flipped_ = offline_->record().flipped;
    online_ = offline_->record().mode == "online";
    if (!offline_->error.empty()) message_ = offline_->error;
    else if (offline_->record().mode == "online") message_ = "Войдите в Lichess для продолжения";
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
    cache_shards();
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
    normal_header_=header;
    gtk_container_set_border_width(GTK_CONTAINER(header), 4);
    title_ = label("Machess · Локальная партия");
    pack(header, title_, true);
    menu_ = action("Меню", [this] { show_menu(menu_); });
    gtk_widget_set_size_request(menu_, 164, 34);
    pack(header, menu_);
    pack(root, header);
#else
    // Hildon may hide the WM app-menu chrome in fullscreen. Keep a native pointer exit.
    auto fullscreen_actions=gtk_hbox_new(FALSE,8);
    normal_header_=fullscreen_actions;
    gtk_container_set_border_width(GTK_CONTAINER(fullscreen_actions),4);
    pack(fullscreen_actions,action("Выйти из полного экрана",[this]{request_fullscreen(false);}),true);
    menu_=action("Меню",[this]{show_menu(menu_);});pack(fullscreen_actions,menu_);
    pack(root,fullscreen_actions);
    gtk_widget_show_all(fullscreen_actions);gtk_widget_hide(fullscreen_actions);
    gtk_widget_set_no_show_all(fullscreen_actions,TRUE);
    auto* native_menu = HILDON_APP_MENU(hildon_app_menu_new());
    for (auto item : std::vector<std::pair<const char *, std::function<void()>>>{
             {"Главное меню", [this] { show_start_screen(); }},
             {"Локальная партия", [this] { local_game(); }},
             {"С компьютером", [this] { bot_dialog(); }},
             {"Lichess", [this] { show_lobby(); }},
             {"Оформление", [this] { show_appearance(); }},
             {"Обновления", [this] { show_updates(); }},
             {"Перевернуть",
              [this] {
                  flip_board();
              }},
             {"Полный экран", [this] {toggle_fullscreen();}},
             {"Действия", [this] { show_menu(nullptr); }}})
        hildon_app_menu_append(native_menu, GTK_BUTTON(action(item.first, item.second)));
    hildon_window_set_app_menu(HILDON_WINDOW(window_), native_menu);
    gtk_widget_show_all(GTK_WIDGET(native_menu));
#endif
    install_review_header(root);
    canvas_ = gtk_drawing_area_new();
    gtk_widget_set_can_focus(canvas_, TRUE);
    pack(root, canvas_, true);
    gtk_widget_add_events(canvas_, GDK_BUTTON_PRESS_MASK | GDK_SCROLL_MASK | GDK_KEY_PRESS_MASK);
    g_signal_connect(canvas_, "expose-event", G_CALLBACK(expose), this);
    g_signal_connect(canvas_, "button-press-event", G_CALLBACK(button), this);
    g_signal_connect(canvas_, "key-press-event", G_CALLBACK(+[](GtkWidget*,GdkEventKey* e,gpointer p)->gboolean {
        return static_cast<App*>(p)->board_key(e);
    }),this);
    g_signal_connect(window_, "key-press-event", G_CALLBACK(+[](GtkWidget*,GdkEventKey* e,gpointer p)->gboolean {
        return static_cast<App*>(p)->window_key(e);
    }),this);
    g_signal_connect(window_, "window-state-event", G_CALLBACK(+[](GtkWidget*,GdkEventWindowState* e,gpointer p)->gboolean {
        auto a=static_cast<App*>(p);
        if(e->changed_mask&GDK_WINDOW_STATE_FULLSCREEN) {
            a->fullscreen_.observe(e->new_window_state&GDK_WINDOW_STATE_FULLSCREEN);
            a->config_.fullscreen=a->fullscreen_.actual;a->save_config();
        }
        return FALSE;
    }),this);
    g_signal_connect(canvas_, "scroll-event",
                     G_CALLBACK(+[](GtkWidget *, GdkEventScroll *e, gpointer p) -> gboolean {
                         auto a = static_cast<App *>(p);
                         if(a->reviewing_) {
                             a->review_scroll_=std::max(0,a->review_scroll_+(e->direction==GDK_SCROLL_UP?-2:2));
                             a->update();return TRUE;
                         }
                         a->move_scroll_ = std::max(
                             0, a->move_scroll_ + (e->direction == GDK_SCROLL_UP ? 2 : -2));
                         a->update();
                         return TRUE;
                     }),
                     this);
    g_signal_connect(window_, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer p) {
                         auto a = static_cast<App *>(p);
                         a->cancel_mate();
                         a->window_ = nullptr;
                         if (gtk_main_level())
                             gtk_main_quit();
                     }),
                     this);
    client_.on_change = [this] {
        if(online_ && client_.game.live()) {mate_armed_=true;leave_review();review_.set_live_online(true);}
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
    if (!offline_->record().moves.empty()) {
        auto u = offline_->record().moves.back();
        last_ = Move{square(u.substr(0, 2)), square(u.substr(2, 2)), u.size() == 5 ? u[4] : char(0)};
    }
    result_seen_=result_signature();
    mate_armed_=result_seen_.empty() && !online_;
    update();
    gtk_widget_show_all(window_);
    gtk_widget_grab_focus(canvas_);
    if (!smoke_ || offline_smoke_ == "start") show_start_screen();
    if(config_.fullscreen)request_fullscreen(true);
    timer_ = g_timeout_add(16, tick, this);
    if (smoke_)
        smoke_timeout_ = g_timeout_add_seconds(
            offline_smoke_=="mate-review"?60:30,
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
    review_.cancel();
    offline_->pause();
    client_.on_change = {};
    if (timer_)
        g_source_remove(timer_);
    if (smoke_timeout_)
        g_source_remove(smoke_timeout_);
    if (window_)
        gtk_widget_destroy(window_);
    for(auto& kv:shards_) for(auto surface:kv.second) cairo_surface_destroy(surface);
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
    bool shattering=!reviewing_ && &b==&board() && mate_.enabled;
    for (int s = 0; s < 64; s++)
        if (!(shattering && s==mate_.square) && b.at(s) != '.' && !(moving && (s == flight.move.to || s == rook_to))) {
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
    if(shattering && mate_.active(monotonic_ms())) {
        auto [px,py]=xy(mate_.square);
        draw_mate(cr,b.at(mate_.square),px+cell*.06,py+cell*.06,cell*.88,x,y,size,monotonic_ms());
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
    if(reviewing_) {draw_review(cr,w,h);return;}
    auto &b = board();
    bool loaded = !online_ || client_.game.loaded || offline_->record().completed();
    if (loaded)
        draw_board(cr, b, bx_, by_, size, flipped_, animation_, selected_, last_);
    else {
        text(cr, "Загрузка партии…", bx_ + 24, by_ + size / 2, 22, "#cccccc", size - 48);
    }
    if(loaded)draw_keyboard(cr);
    bool topwhite = flipped_, bottomwhite = !flipped_;
    auto player = [&](bool white, double y) {
        std::string name = online_ ? (white ? (client_.game.white_name.empty()?"Белые":client_.game.white_name) : (client_.game.black_name.empty()?"Чёрные":client_.game.black_name))
                                   : offline_->record().mode == "bot" ? (white == offline_->record().human_white ? "Вы" : "Stockfish") : (white ? "Белые" : "Чёрные");
        text(cr, white ? "БЕЛЫЕ" : "ЧЁРНЫЕ", left, y, 13, "#aaaaaa", side);
        rect(cr, left, y + 30, 38, 38, config_.accent, .18);
        text(cr, name.empty() ? "?" : name.substr(0, g_utf8_next_char(name.c_str()) - name.c_str()),
             left + 10, y + 32, 26, config_.accent, 32);
        text(cr, name, left + 48, y + 28, 22, "#eeeeee", side - 45);
        text(cr, online_ ? "Lichess" : offline_->record().mode == "bot" && white != offline_->record().human_white ? "На устройстве" : "За устройством", left, y + 79, 16, "#aaaaaa", side);
        if (online_ && client_.game.loaded)
            text(cr, clock_text(client_.game.clock.remaining(white, monotonic_ms())), left, y + 113,
                 40, b.white() == white ? config_.accent : "#eeeeee", side);
        else
            text(cr, online_?"Часы не сохранены":"Без часов", left, y + 120, 23, "#dddddd", side);
    };
    player(topwhite, top);
    rect(cr, left, by_ + size * .50, side + 8, 1, "#363636");
    player(bottomwhite, by_ + size * .55);
    text(cr, "ПАРТИЯ", right, top, 13, "#aaaaaa", right_width);
    text(cr, online_ ? "Lichess" : offline_->record().mode == "bot" ? "Компьютер" : "Локально", right, top + 27, 23, "#eeeeee", right_width);
    text(cr, online_ ? "Board API" : offline_->record().mode == "bot" ? "Уровень " + std::to_string(offline_->record().engine.level) : "Два игрока", right, top + 59, 19, "#cccccc", right_width);
    if (online_)
        text(cr, current_result()?"Завершена":client_.game_ready ? "Синхронизировано" : "Подключение…", right, top + 89, 14,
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
    else if(auto r=current_result()) status=r->title+" · "+r->score;
    else if (online_) {
        status = !client_.game.live() && loaded  ? "Партия завершена"
                 : !client_.pending_move.empty() ? "Ход отправлен"
                 : client_.game_ready
                     ? (b.white() == client_.own_white() ? "Ваш ход" : "Ход соперника")
                     : "Переподключение…";
    } else
        status = offline_->record().terminal == "resigned" ? "Вы сдались"
                 : offline_->record().terminal == "draw" ? "Ничья"
                 : !b.outcome().empty() ? b.outcome()
                 : offline_->record().mode == "bot" ? (offline_->bot_turn() ? "Компьютер думает…" : "Ваш ход")
                 : (b.white() ? "Ход белых" : "Ход чёрных");
    displayed_status_=status;
    text(cr, status, right, by_ + size - 61, 16, config_.accent, right_width);
    if (online_ && !client_.message.empty())
        text(cr, client_.message, right, by_ + size - 32, 14, "#cccccc", right_width);
    else if (!sans.empty()) {
        auto r=current_result();
        if(r && r->mate) draw_badge(cr,Quality::Mate,right,by_+size-29,18);
        text(cr, sans.back(), right+(r && r->mate?24:0), by_ + size - 32, 20, "#cccccc", right_width-24);
    }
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
        a->selected_ = -1;a->keyboard_.reset();a->key_feedback_.clear();
        a->update();
        return TRUE;
    }
    if (e->button != 1)
        return FALSE;
    gtk_widget_grab_focus(a->canvas_);
    a->keyboard_.reset();a->key_feedback_.clear();
    if(a->reviewing_) {
        double right=a->bx_+8*a->cell_+28;
        int row=int((e->y-a->by_-42)/29);
        int rows=std::max(1,int((8*a->cell_-50)/29));
        if(e->x>=right && e->y>=a->by_+42 && row<rows)
            a->select_review(a->review_scroll_+row+1);
        return TRUE;
    }
    int x = int((e->x - a->bx_) / a->cell_), y = int((e->y - a->by_) / a->cell_);
    if (e->x >= a->bx_ && e->y >= a->by_ && x >= 0 && x < 8 && y >= 0 && y < 8)
        a->click((a->flipped_ ? y : 7 - y) * 8 + (a->flipped_ ? 7 - x : x));
    else if (e->x < a->bx_ - 20)
        a->profile(e->y > a->by_ + a->cell_ * 4 ? !a->flipped_ : a->flipped_);
    return TRUE;
}
void App::click(int sq, char promotion) {
    if(!can_input())return;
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
            if(promotion) {
                auto choice=std::find_if(choices.begin(),choices.end(),[&](Move m){return m.promotion==promotion;});
                if(choice==choices.end())return;
                move=*choice;
            } else if (choices.size() > 1) {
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
    if(!can_input())return;
    selected_ = -1;
    message_.clear();
    move_scroll_ = 0;
    if (online_) {
        if (!client_.submit(m.uci()))
            message_ = "Ход недоступен";
        update();
        return;
    }
    if (!offline_->human_move(m.uci())) {
        report(offline_->error.empty() ? "Ход недоступен" : offline_->error);
        return;
    }
    offline_changed();
}
void App::offline_changed() {
    if (offline_->applied) {
        auto m = *offline_->applied;
        char p = offline_->board().at(m.to);
        if (m.promotion) p = offline_->board().white() ? 'p' : 'P';
        last_ = m;
        animation_.start(m, p, monotonic_ms(), config_.duration, config_.motion);
        mate_move_=offline_->board().outcome()=="Мат";
        offline_->applied.reset();
        selected_ = -1;
        move_scroll_ = 0;
    }
    if (!offline_->error.empty()) message_ = offline_->error;
    update();
}
void App::update() {
    if (!window_) return;
#ifdef HAVE_HILDON
    if(normal_header_)gtk_widget_set_visible(normal_header_,fullscreen_.actual && !reviewing_);
#endif
    const char* title = online_ ? "Machess · Lichess" : offline_->record().mode == "bot" ? "Machess · С компьютером" : "Machess · Локальная партия";
    if (title_) gtk_label_set_text(GTK_LABEL(title_), title);
    gtk_window_set_title(GTK_WINDOW(window_), title);
    gtk_widget_set_tooltip_text(canvas_, message_.empty() ? nullptr : message_.c_str());
    gtk_widget_queue_draw(canvas_);
}
void App::local_game() {
    keyboard_.reset();key_feedback_.clear();
    cancel_mate();
    leave_review();
    Session s; s.flipped = flipped_;
    if (!offline_->replace(s)) {report(offline_->error); return;}
    client_.close_game(); online_ = false;result_seen_.clear();
    last_.reset(); animation_.finish(); selected_ = -1;
    message_.clear(); move_scroll_ = 0; update();
}
void App::flip_board() {
    keyboard_.reset();key_feedback_.clear();
    cancel_mate();
    if (!reviewing_ && !offline_->flip(!flipped_)) {report(offline_->error);return;}
    animation_.finish(); flipped_ = !flipped_; selected_ = -1; message_.clear();update();
}
bool App::open_online(const std::string& id, const std::string& color) {
    keyboard_.reset();key_feedback_.clear();
    leave_review();review_.set_live_online(true);
    Session s; s.mode="online"; s.online_id=id; s.owner=client_.account_id; s.flipped=color=="black";
    // The controller cancels/reaps UCI before any Board API game can be opened.
    if (!offline_->replace(s)) {report(offline_->error);return false;}
    cancel_mate();mate_armed_=false;
    online_=true; result_seen_.clear();message_.clear();selected_=-1;last_.reset();animation_.finish();flipped_=s.flipped;
    client_.open_game(id);update();return true;
}

void App::refresh_bot_versions(const std::string& prefer) {
    if (!bot_version_) return;
    auto installed = engine_store_ ? engine_store_->installed() : std::vector<std::string>{};
    std::string target = prefer;
    bot_updating_ = true;
    if (target.empty()) {
        int active = gtk_combo_box_get_active(GTK_COMBO_BOX(bot_version_));
        if (active > 0 && size_t(active - 1) < bot_versions_.size())
            target = bot_versions_[active - 1];
    }
    GtkTreeModel *model = gtk_combo_box_get_model(GTK_COMBO_BOX(bot_version_));
    int count = model ? gtk_tree_model_iter_n_children(model, nullptr) : 0;
    for (int i = 0; i < count; ++i) gtk_combo_box_remove_text(GTK_COMBO_BOX(bot_version_), 0);
    bot_versions_ = installed;
    gtk_combo_box_append_text(GTK_COMBO_BOX(bot_version_), "Системный Stockfish");
    int active = 0;
    for (size_t i = 0; i < bot_versions_.size(); ++i) {
        gtk_combo_box_append_text(GTK_COMBO_BOX(bot_version_), bot_versions_[i].c_str());
        if (bot_versions_[i] == target) active = int(i) + 1;
    }
    gtk_combo_box_set_active(GTK_COMBO_BOX(bot_version_), active);
    if (!prefer.empty() && active > 0 && engine_store_ && bot_exe_) {
        auto path = engine_store_->installed_executable(bot_versions_[active - 1]);
        if (!path.empty()) {
            gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(bot_exe_), path.c_str());
            bot_manual_ = false;
        }
    }
    bot_updating_ = false;
}
void App::bot_dialog(bool configure) {
    auto d = gtk_dialog_new_with_buttons(configure ? "Движок" : "С компьютером", GTK_WINDOW(window_),
        GTK_DIALOG_DESTROY_WITH_PARENT, "Отмена", GTK_RESPONSE_CANCEL,
        configure ? "Применить" : "Играть", GTK_RESPONSE_ACCEPT, nullptr);
    gtk_window_set_default_size(GTK_WINDOW(d), 480, -1);
    auto box = GTK_DIALOG(d)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_set_spacing(GTK_BOX(box), 8);
    auto combo = [&](GtkWidget* parent, const char* name, const char* title, std::vector<const char*> options, int active) {
        auto row = gtk_hbox_new(FALSE, 10);pack(row, label(title), true);
        auto w = gtk_combo_box_new_text();gtk_widget_set_name(w, name);
        for (auto v : options) gtk_combo_box_append_text(GTK_COMBO_BOX(w), v);
        gtk_combo_box_set_active(GTK_COMBO_BOX(w), active);gtk_widget_set_size_request(w, 260, 40);
        pack(row, w);pack(parent, row);return w;
    };
    auto color = combo(box, "bot-color", "Ваш цвет", {"Белые", "Чёрные"}, offline_->record().human_white ? 0 : 1);
    gtk_widget_set_sensitive(color, !configure);
    auto level = combo(box, "bot-level", "Уровень", {"1 · Начальный", "2 · Лёгкий", "3 · Умеренный", "4 · Средний", "5 · Сложный", "6 · Сильный", "7 · Очень сильный", "8 · Максимальный"}, offline_->record().engine.level - 1);
    auto extra = gtk_expander_new("Движок");pack(box, extra);
    gtk_expander_set_expanded(GTK_EXPANDER(extra), configure);
    auto settings = gtk_vbox_new(FALSE, 8);gtk_container_add(GTK_CONTAINER(extra), settings);
    auto file = [&](const char* title, const std::string& path) {
        auto row = gtk_hbox_new(FALSE, 10);pack(row, label(title), true);
        auto w = gtk_file_chooser_button_new(title, GTK_FILE_CHOOSER_ACTION_OPEN);
        if (!path.empty()) gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(w), path.c_str());
        gtk_widget_set_size_request(w, 260, 40);pack(row, w);pack(settings, row);return w;
    };
    bot_versions_ = engine_store_ ? engine_store_->installed() : std::vector<std::string>{};
    auto vrow = gtk_hbox_new(FALSE, 10); pack(vrow, label("Версия"), true);
    auto version = gtk_combo_box_new_text(); gtk_widget_set_name(version, "bot-version");
    gtk_combo_box_append_text(GTK_COMBO_BOX(version), "Системный Stockfish");
    for (auto& v : bot_versions_) gtk_combo_box_append_text(GTK_COMBO_BOX(version), v.c_str());
    gtk_widget_set_size_request(version, 260, 40);
    pack(vrow, version); pack(settings, vrow);
    std::string recorded = offline_->record().engine.executable;
    std::string chosen_path;
    int version_active = 0;
    bool manual = false;
    if (!recorded.empty()) {
        chosen_path = recorded;
        for (size_t i = 0; i < bot_versions_.size(); ++i)
            if (engine_store_ && engine_store_->installed_executable(bot_versions_[i]) == recorded) {
                version_active = int(i) + 1;
                break;
            }
        if (version_active == 0) manual = true;
    } else {
        std::string selected_exe = engine_store_ ? engine_store_->executable() : std::string{};
        std::string discovered = Uci::discover();
        chosen_path = !selected_exe.empty() ? selected_exe : discovered;
        for (size_t i = 0; i < bot_versions_.size(); ++i)
            if (!chosen_path.empty() && engine_store_ &&
                engine_store_->installed_executable(bot_versions_[i]) == chosen_path) {
                version_active = int(i) + 1;
                break;
            }
    }
    bot_manual_ = manual;
    gtk_combo_box_set_active(GTK_COMBO_BOX(version), version_active);
    auto download = action("Скачать Stockfish…", [this] {
        show_engine_download(false, [this] {
            refresh_bot_versions(engine_store_ ? engine_store_->selected() : std::string{});
        });
    });
    gtk_widget_set_name(download, "bot-download-stockfish");
    gtk_widget_set_sensitive(download, bool(engine_store_));
    pack(settings, download);
    auto exe = file("Исполняемый файл", chosen_path);
    gtk_widget_set_name(exe, "bot-executable");
    bot_dialog_ = d; bot_version_ = version; bot_exe_ = exe; bot_updating_ = false;
    g_signal_connect(version, "changed", G_CALLBACK(+[](GtkComboBox *combo, gpointer p) {
        auto a = static_cast<App*>(p);
        if (a->bot_updating_ || !a->bot_exe_) return;
        int active = gtk_combo_box_get_active(combo);
        a->bot_updating_ = true;
        if (active <= 0) {
            gtk_file_chooser_unselect_all(GTK_FILE_CHOOSER(a->bot_exe_));
            a->bot_manual_ = false;
        } else if (size_t(active - 1) < a->bot_versions_.size() && a->engine_store_) {
            auto path = a->engine_store_->installed_executable(a->bot_versions_[active - 1]);
            if (!path.empty()) gtk_file_chooser_set_filename(GTK_FILE_CHOOSER(a->bot_exe_), path.c_str());
            a->bot_manual_ = false;
        }
        a->bot_updating_ = false;
    }), this);
    g_signal_connect(exe, "file-set", G_CALLBACK(+[](GtkFileChooser *chooser, gpointer p) {
        auto a = static_cast<App*>(p);
        if (a->bot_updating_ || !a->bot_version_ || !a->engine_store_) return;
        gchar *filename = gtk_file_chooser_get_filename(chooser);
        std::string path = filename ? filename : "";
        g_free(filename);
        if (path.empty()) return;
        int matched = 0;
        for (size_t i = 0; i < a->bot_versions_.size(); ++i)
            if (a->engine_store_->installed_executable(a->bot_versions_[i]) == path) {
                matched = int(i) + 1;
                break;
            }
        a->bot_updating_ = true;
        gtk_combo_box_set_active(GTK_COMBO_BOX(a->bot_version_), matched);
        a->bot_updating_ = false;
        a->bot_manual_ = matched == 0;
    }), this);
    struct Binding {App* app; GtkWidget *color, *level, *exe, *version; bool configure;};
    auto b = new Binding{this, color, level, exe, version, configure};
    g_signal_connect_data(d, "response", G_CALLBACK(+[](GtkDialog* dialog, int response, gpointer ptr) {
        auto b = static_cast<Binding*>(ptr);auto a = b->app;
        if (response == GTK_RESPONSE_ACCEPT) {
            EngineSettings engine;
            engine.level = gtk_combo_box_get_active(GTK_COMBO_BOX(b->level)) + 1;
            engine.profile = "stockfish";
            int active = gtk_combo_box_get_active(GTK_COMBO_BOX(b->version));
            std::string chosen;
            if (active > 0 && size_t(active - 1) < a->bot_versions_.size() && a->engine_store_)
                chosen = a->engine_store_->installed_executable(a->bot_versions_[active - 1]);
            std::string path;
            auto filename = gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(b->exe));
            if (filename) {path = filename; g_free(filename);}
            if (!chosen.empty()) engine.executable = chosen;
            else if (active > 0 || a->bot_manual_) engine.executable = path;
            else engine.executable = "";
            if (!b->configure) {
                std::string effective = engine.executable.empty() ? Uci::discover() : engine.executable;
                if (effective.empty() || access(effective.c_str(), X_OK) != 0) {
                    auto m = gtk_message_dialog_new(GTK_WINDOW(dialog), GTK_DIALOG_MODAL,
                        GTK_MESSAGE_WARNING, GTK_BUTTONS_NONE, "%s",
                        "Stockfish не найден.\nСкачайте версию движка или укажите путь к исполняемому файлу.");
                    gtk_dialog_add_buttons(GTK_DIALOG(m), "Отмена", GTK_RESPONSE_CANCEL,
                                           "Скачать Stockfish…", GTK_RESPONSE_ACCEPT, nullptr);
                    int r = gtk_dialog_run(GTK_DIALOG(m));
                    gtk_widget_destroy(m);
                    if (r == GTK_RESPONSE_ACCEPT)
                        a->show_engine_download(false, [a] {
                            a->refresh_bot_versions(a->engine_store_ ? a->engine_store_->selected() : std::string{});
                        });
                    return;
                }
            }
            if (active > 0 && a->engine_store_ && size_t(active - 1) < a->bot_versions_.size())
                a->engine_store_->select(a->bot_versions_[active - 1]);
            Session s; s.mode = "bot"; s.engine = engine;
            s.human_white = gtk_combo_box_get_active(GTK_COMBO_BOX(b->color)) == 0;
            s.flipped = !s.human_white;
            bool ok = b->configure ? a->offline_->configure(engine) : a->offline_->replace(s);
            if (ok) {
                a->leave_review();
                a->client_.close_game();a->online_ = false;a->message_.clear();a->selected_ = -1;
                a->keyboard_.reset();a->key_feedback_.clear();
                a->cancel_mate();a->animation_.finish();a->flipped_ = a->offline_->record().flipped;
                if (!b->configure) {a->last_.reset();a->result_seen_.clear();}
                a->update();
            } else a->report(a->offline_->error);
        }
        gtk_widget_destroy(GTK_WIDGET(dialog));
    }), b, +[](gpointer p, GClosure*) {delete static_cast<Binding*>(p);}, GConnectFlags(0));
    g_signal_connect(d, "destroy", G_CALLBACK(+[](GtkWidget* widget, gpointer p) {
        auto a = static_cast<App*>(p);
        if (a->bot_dialog_ == widget) {
            a->bot_dialog_ = nullptr; a->bot_version_ = nullptr; a->bot_exe_ = nullptr;
            a->bot_manual_ = false; a->bot_updating_ = false;
            a->engines_on_installed_ = {};
            a->bot_versions_.clear();
        }
    }), this);
    present_panel(d);
}
void App::refresh_engines_combo(const std::string& prefer) {
    if (!engines_combo_ || !engine_store_) return;
    auto versions = engine_store_->versions();
    auto installed = engine_store_->installed();
    std::set<std::string> present(installed.begin(), installed.end());
    std::string signature;
    for (auto& a : versions) signature += a.version + (present.count(a.version) ? "+" : "-") + ";";
    if (signature == engines_combo_signature_ && prefer.empty()) return;
    std::string target = prefer;
    if (target.empty()) {
        int active = gtk_combo_box_get_active(GTK_COMBO_BOX(engines_combo_));
        if (active >= 0 && size_t(active) < engines_combo_versions_.size())
            target = engines_combo_versions_[size_t(active)];
    }
    for (size_t i = 0; i < engines_combo_versions_.size(); ++i)
        gtk_combo_box_remove_text(GTK_COMBO_BOX(engines_combo_), 0);
    engines_combo_versions_.clear();
    int active = -1;
    for (auto& a : versions) {
        std::string text = a.version + (present.count(a.version) ? " · установлена" : "");
        gtk_combo_box_append_text(GTK_COMBO_BOX(engines_combo_), text.c_str());
        engines_combo_versions_.push_back(a.version);
        if (a.version == target) active = int(engines_combo_versions_.size()) - 1;
    }
    if (active < 0 && !engines_combo_versions_.empty()) active = 0;
    if (!engines_combo_versions_.empty()) gtk_combo_box_set_active(GTK_COMBO_BOX(engines_combo_), active);
    engines_combo_signature_ = signature;
}
void App::show_engine_download(bool missing, std::function<void()> on_installed) {
    if (engines_dialog_) {
        engines_missing_ = engines_missing_ || missing;
        if (on_installed) engines_on_installed_ = std::move(on_installed);
        gtk_window_present(GTK_WINDOW(engines_dialog_));
        return;
    }
    engines_missing_ = missing;
    engines_on_installed_ = std::move(on_installed);
    engines_download_version_.clear();
    engines_downloaded_ = false;
    engines_error_note_.clear();
    engines_combo_signature_ = "@";
    engines_combo_versions_.clear();
    engines_need_check_ = false;
    auto d = gtk_dialog_new_with_buttons("Stockfish", GTK_WINDOW(window_),
        GTK_DIALOG_DESTROY_WITH_PARENT, "Закрыть", GTK_RESPONSE_CLOSE, nullptr);
    engines_dialog_ = d;
    gtk_window_set_default_size(GTK_WINDOW(d), 460, -1);
    auto box = GTK_DIALOG(d)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(box), 12);
    gtk_box_set_spacing(GTK_BOX(box), 8);
    engines_hint_ = gtk_label_new(missing
        ? "Stockfish не найден. Скачайте версию движка или укажите путь в настройках."
        : "Выберите версию Stockfish для загрузки.");
    gtk_label_set_line_wrap(GTK_LABEL(engines_hint_), TRUE);
    gtk_misc_set_alignment(GTK_MISC(engines_hint_), 0, .5);
    gtk_widget_set_size_request(engines_hint_, 420, -1);
    pack(box, engines_hint_);
    auto row = gtk_hbox_new(FALSE, 8);
    pack(row, label("Версия"), true);
    engines_combo_ = gtk_combo_box_new_text();
    gtk_widget_set_name(engines_combo_, "engine-version");
    gtk_widget_set_size_request(engines_combo_, 280, 40);
    pack(row, engines_combo_);
    pack(box, row);
    engines_status_ = gtk_label_new(engine_store_ ? "Загрузка списка версий…" : engine_store_error_.c_str());
    gtk_label_set_line_wrap(GTK_LABEL(engines_status_), TRUE);
    gtk_misc_set_alignment(GTK_MISC(engines_status_), 0, .5);
    gtk_widget_set_size_request(engines_status_, 420, -1);
    pack(box, engines_status_);
    engines_progress_ = gtk_progress_bar_new();
    pack(box, engines_progress_);
    auto actions_row = gtk_hbox_new(FALSE, 8);
    pack(box, actions_row);
    auto add = [&](GtkWidget* widget) { pack(actions_row, widget, true); };
    engines_download_ = action("Скачать", [this] {
        if (!engine_store_) return;
        int active = gtk_combo_box_get_active(GTK_COMBO_BOX(engines_combo_));
        if (active < 0 || size_t(active) >= engines_combo_versions_.size()) return;
        auto version = engines_combo_versions_[size_t(active)];
        engines_error_note_.clear();
        engines_downloaded_ = false;
        if (engine_store_->download(version)) {
            engines_download_version_ = version;
            engines_tick();
        }
    });
    gtk_widget_set_name(engines_download_, "engine-download");
    add(engines_download_);
    engines_cancel_ = action("Отмена", [this] {
        if (!engine_store_) return;
        engine_store_->cancel();
        engines_tick();
    });
    add(engines_cancel_);
    engines_retry_ = action("Повторить", [this] {
        if (!engine_store_) return;
        engines_error_note_.clear();
        engines_downloaded_ = false;
        engines_download_version_.clear();
        engine_store_->check();
        engines_tick();
    });
    gtk_widget_set_no_show_all(engines_retry_, TRUE);
    gtk_widget_hide(engines_retry_);
    add(engines_retry_);
    if (missing) {
        engines_play_ = action("Играть", [this] {
            gtk_widget_destroy(engines_dialog_);
            bot_dialog();
        });
        gtk_widget_set_no_show_all(engines_play_, TRUE);
        gtk_widget_hide(engines_play_);
        add(engines_play_);
        engines_path_ = action("Указать путь…", [this] {
            gtk_widget_destroy(engines_dialog_);
            bot_dialog(true);
        });
        add(engines_path_);
    }
    g_signal_connect(d, "response", G_CALLBACK(+[](GtkDialog* dialog, gint, gpointer) {
        gtk_widget_destroy(GTK_WIDGET(dialog));
    }), nullptr);
    g_signal_connect(d, "destroy", G_CALLBACK(+[](GtkWidget* widget, gpointer p) {
        auto a = static_cast<App*>(p);
        if (a->engines_dialog_ == widget) {
            if (a->engine_store_ && a->engine_store_->busy()) a->engine_store_->cancel();
            a->engines_dialog_ = a->engines_hint_ = a->engines_combo_ = a->engines_status_ = nullptr;
            a->engines_progress_ = a->engines_download_ = a->engines_cancel_ = nullptr;
            a->engines_retry_ = a->engines_play_ = a->engines_path_ = nullptr;
            a->engines_combo_versions_.clear();
            a->engines_combo_signature_ = "@";
            a->engines_download_version_.clear();
            a->engines_downloaded_ = false;
            a->engines_need_check_ = false;
            a->engines_error_note_.clear();
            a->engines_on_installed_ = {};
        }
    }), this);
    if (engine_store_) {
        if (!engine_store_->busy()) engine_store_->check();
        else engines_need_check_ = true;
    }
    present_panel(d);
    engines_tick();
}
void App::engines_tick() {
    if (!engines_dialog_) return;
    if (!engine_store_) {
        gtk_label_set_text(GTK_LABEL(engines_status_), engine_store_error_.c_str());
        gtk_widget_set_sensitive(engines_combo_, FALSE);
        gtk_widget_set_sensitive(engines_download_, FALSE);
        gtk_widget_set_sensitive(engines_cancel_, FALSE);
        gtk_widget_hide(engines_progress_);
        return;
    }
    if (engines_need_check_ && !engine_store_->busy()) {
        engines_need_check_ = false;
        engine_store_->check();
    }
    auto state = engine_store_->state();
    bool busy = engine_store_->busy();
    if (!busy) {
        if (!engines_download_version_.empty()) {
            if (state == EngineStoreState::Ready) {
                auto version = engines_download_version_;
                engines_download_version_.clear();
                engines_error_note_.clear();
                if (engine_store_->select(version)) {
                    engines_downloaded_ = true;
                } else {
                    engines_downloaded_ = false;
                    engines_error_note_ = "Не удалось сохранить выбор движка";
                }
                refresh_engines_combo(version);
                if (engines_downloaded_ && engines_on_installed_) engines_on_installed_();
            } else if (state == EngineStoreState::Error || state == EngineStoreState::Cancelled) {
                engines_download_version_.clear();
                engines_downloaded_ = false;
            }
        }
        if (state == EngineStoreState::Ready && !engine_store_->versions().empty()) refresh_engines_combo();
        else if (engine_store_->versions().empty()) refresh_engines_combo();
    }
    bool downloading = busy && state == EngineStoreState::Downloading;
    std::string status;
    if (busy) {
        if (state == EngineStoreState::Checking) status = "Загрузка списка версий…";
        else if (downloading) {
            int pct = int(engine_store_->progress() * 100.);
            status = "Загрузка " + engines_download_version_ + "… " + std::to_string(pct) + "%";
        } else status = engine_store_->message();
    } else if (state == EngineStoreState::Ready && engines_downloaded_) status = "Готово";
    else status = engine_store_->message();
    if (!engines_error_note_.empty()) status = engines_error_note_;
    gtk_label_set_text(GTK_LABEL(engines_status_), status.c_str());
    if (downloading) {
        gtk_widget_show(engines_progress_);
        gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(engines_progress_), engine_store_->progress());
    } else gtk_widget_hide(engines_progress_);
    bool have_versions = !engine_store_->versions().empty();
    int active = gtk_combo_box_get_active(GTK_COMBO_BOX(engines_combo_));
    gtk_widget_set_sensitive(engines_combo_, have_versions && !busy && state != EngineStoreState::Checking);
    gtk_widget_set_sensitive(engines_download_, have_versions && !busy && active >= 0);
    gtk_widget_set_sensitive(engines_cancel_, busy);
    bool show_retry = !busy && (state == EngineStoreState::Error || state == EngineStoreState::Cancelled ||
                                (state == EngineStoreState::Ready && !have_versions));
    if (show_retry) gtk_widget_show(engines_retry_); else gtk_widget_hide(engines_retry_);
    gtk_widget_set_sensitive(engines_retry_, show_retry);
    if (engines_play_) {
        bool can_play = !busy && (engines_downloaded_ || !engine_store_->selected().empty());
        if (can_play) gtk_widget_show(engines_play_); else gtk_widget_hide(engines_play_);
        gtk_widget_set_sensitive(engines_play_, can_play);
    }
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
bool App::engine_available() const {
    if (!offline_->record().engine.executable.empty()) return true;
    if (engine_store_ && !engine_store_->executable().empty()) return true;
    return !Uci::discover().empty();
}
void App::start_stockfish() {
    if (!engine_available()) {
        show_engine_download(true);
        return;
    }
    bot_dialog();
}
void App::show_start_screen() {
    if (start_panel_) {
        gtk_window_present(GTK_WINDOW(start_panel_));
        return;
    }
    cancel_mate();
    animation_.finish();
    auto d = gtk_dialog_new_with_buttons("Machess", GTK_WINDOW(window_),
                                         GTK_DIALOG_DESTROY_WITH_PARENT, "К доске",
                                         GTK_RESPONSE_CLOSE, nullptr);
    start_panel_ = d;
    gtk_window_set_default_size(GTK_WINDOW(d), 560, -1);
    auto box = GTK_DIALOG(d)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(box), 18);
    gtk_box_set_spacing(GTK_BOX(box), 10);
    auto heading = gtk_label_new(nullptr);
    gtk_label_set_markup(GTK_LABEL(heading), "<span size='xx-large' weight='bold'>Machess</span>");
    gtk_misc_set_alignment(GTK_MISC(heading), 0, .5);
    pack(box, heading);
    const auto &rec = offline_->record();
    if (rec.terminal == "playing" && !rec.moves.empty()) {
        std::string detail = rec.mode == "online" ? "Lichess"
                             : rec.mode == "bot" ? "С компьютером · Stockfish · уровень " + std::to_string(rec.engine.level)
                             : "Локальная партия";
        detail += " · ходов: " + std::to_string(rec.moves.size());
        auto card = gtk_vbox_new(FALSE, 4);
        gtk_container_set_border_width(GTK_CONTAINER(card), 8);
        auto caption = label(detail);
        gtk_label_set_line_wrap(GTK_LABEL(caption), TRUE);
        pack(card, caption);
        pack(card, action("Продолжить партию", [this, d] {
                 (void)this;
                 gtk_widget_destroy(d);
             }));
        pack(box, card);
    }
    pack(box, action("Играть со Stockfish", [this, d] {
             gtk_widget_destroy(d);
             start_stockfish();
         }));
    pack(box, action("Локальная партия (двое)", [this, d] {
             gtk_widget_destroy(d);
             local_game();
         }));
    pack(box, action("Lichess", [this, d] {
             gtk_widget_destroy(d);
             show_lobby();
         }));
    pack(box, action("Оформление", [this, d] {
             gtk_widget_destroy(d);
             show_appearance();
         }));
    pack(box, action("Обновления", [this, d] {
             gtk_widget_destroy(d);
             show_updates();
         }));
    auto download = gtk_button_new_with_label("Скачать Stockfish…");
    gtk_widget_set_name(download, "start-download-stockfish");
    gtk_widget_set_sensitive(download, bool(engine_store_));
    gtk_widget_set_tooltip_text(download, "Загрузить Stockfish с выбором версии");
    pack(box, download);
    g_signal_connect(download, "clicked", G_CALLBACK(+[](GtkButton *button, gpointer p) {
                         auto a = static_cast<App *>(p);
                         auto panel = gtk_widget_get_toplevel(GTK_WIDGET(button));
                         if (panel) gtk_widget_destroy(panel);
                         a->show_engine_download(false);
                     }),
                     this);
    g_signal_connect(d, "response", G_CALLBACK(+[](GtkDialog *dialog, gint, gpointer) {
                         gtk_widget_destroy(GTK_WIDGET(dialog));
                     }),
                     nullptr);
    g_signal_connect(d, "destroy", G_CALLBACK(+[](GtkWidget *, gpointer p) {
                         auto a = static_cast<App *>(p);
                         a->start_panel_ = nullptr;
                     }),
                     this);
    present_panel(d);
}
void App::show_menu(GtkWidget *anchor) {
    auto d =
        gtk_dialog_new_with_buttons("Machess", GTK_WINDOW(window_), GTK_DIALOG_DESTROY_WITH_PARENT,
                                    "Закрыть", GTK_RESPONSE_CLOSE, nullptr);
    gtk_window_set_default_size(GTK_WINDOW(d), 340, -1);
    auto scroll=gtk_scrolled_window_new(nullptr,nullptr);
    gtk_scrolled_window_set_policy(GTK_SCROLLED_WINDOW(scroll),GTK_POLICY_NEVER,GTK_POLICY_AUTOMATIC);
    gtk_widget_set_size_request(scroll,-1,std::min(360,gdk_screen_get_height(gtk_widget_get_screen(window_))-120));
    pack(GTK_DIALOG(d)->vbox,scroll,true);
    auto box=gtk_vbox_new(FALSE,6);
    gtk_scrolled_window_add_with_viewport(GTK_SCROLLED_WINDOW(scroll),box);
    gtk_container_set_border_width(GTK_CONTAINER(box), 10);
    gtk_box_set_spacing(GTK_BOX(box), 6);
    auto add = [&](const char *s, std::function<void()> f) {
        pack(box, action(s, [d, f] {
                 gtk_widget_destroy(d);
                 f();
             }));
    };
    add("Главное меню", [this] { show_start_screen(); });
    add(fullscreen_.actual?"Выйти из полного экрана":"На весь экран",[this]{toggle_fullscreen();});
    if(current_result()) {
        add("Результат", [this] {show_result();});
        add("Разбор", [this] {show_review();});
    }
    add("Новая локальная партия", [this] { local_game(); });
    add("С компьютером", [this] { bot_dialog(); });
    add("Lichess", [this] { show_lobby(); });
    add("Оформление", [this] { show_appearance(); });
    add("Обновления", [this] { show_updates(); });
    add("Перевернуть доску", [this] {
        flip_board();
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
    } else if (!online_ && offline_->record().terminal == "playing") {
        if (offline_->board().claimable_draw())
            add("Заявить ничью", [this] { offline_->finish("draw"); offline_changed(); });
        if (offline_->record().mode == "bot" && offline_->board().outcome().empty()) {
            add("Сдаться", [this] { if (confirm("Сдаться в этой партии?")) {offline_->finish("resigned");offline_changed();} });
            add("Настроить движок", [this] { bot_dialog(true); });
            if (!offline_->error.empty()) add("Повторить", [this] {offline_->retry();message_.clear();update();});
            add("Продолжить вдвоём", [this] {
                if (confirm("Продолжить эту партию вдвоём?")) {offline_->to_local();message_.clear();offline_changed();}
            });
        }
    }
    if (!offline_->record().online_id.empty())
        add("Продолжить на Lichess", [this] {
            if (client_.authenticated && client_.account_id == offline_->record().owner)
                open_online(offline_->record().online_id, flipped_ ? "black" : "white");
            else {report("Войдите в прежний аккаунт Lichess");show_lobby();}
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
    cancel_mate();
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
    select(motion, "Мат", "mate-effect", &config_.mate_effect,
           {{"porcelain", "Фарфор"}, {"burst", "Разлёт"}});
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
                            if (!open_online(summary.id, summary.color)) return;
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
                 offline_->pause();
                 client_.logout();
                 message_ = "Войдите в Lichess для продолжения";update();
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
    leave_review();
    offline_->pause();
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
                         if (!a->online_ && a->offline_->record().mode != "online") a->offline_->retry();
                     }),
                     this);
    present_panel(lobby_);
}
gboolean App::tick(gpointer p) {
    auto a = static_cast<App *>(p);
    try {
        a->client_.tick();
        a->updates_tick();
        if(a->engine_store_) a->engine_store_->tick();
        a->engines_tick();
        a->sync_result();
        auto reviewed=a->review_.evaluated();bool was_reviewing=a->review_.running();
        a->review_.tick();
        if(a->reviewing_ && (reviewed!=a->review_.evaluated() || was_reviewing!=a->review_.running())) a->update();
        bool was_searching = a->offline_->engine_searching();
        a->offline_->tick();
        if (was_searching != a->offline_->engine_searching()) a->update();
        if (!a->online_ && (a->offline_->applied || a->message_ != a->offline_->error)) {
            if (!a->offline_->error.empty() || a->offline_->applied) a->offline_changed();
        }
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
        if(a->offline_smoke_.rfind("updates",0)==0) a->updates_smoke_tick();
        else if(a->offline_smoke_.rfind("keyboard",0)==0 || a->offline_smoke_.rfind("fullscreen",0)==0) a->input_smoke_tick();
        else if(a->offline_smoke_.rfind("motion-",0)==0 || a->offline_smoke_.rfind("burst-",0)==0) a->motion_smoke_tick();
        else if(a->offline_smoke_.rfind("result-",0)==0 || a->offline_smoke_=="mate-review" || a->offline_smoke_.rfind("review-",0)==0) a->results_smoke_tick();
        else if (!a->offline_smoke_.empty()) a->offline_smoke_tick();
        else if (a->smoke_) a->smoke_tick();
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
    gdk_window_process_all_updates();
    gdk_display_sync(w?gtk_widget_get_display(w):gdk_display_get_default());
    // NULL captures the visible desktop including dialogs. Reading an obscured
    // client drawable would contain undefined X11 pixels, not a composed screenshot.
    auto drawable=w?w->window:gdk_get_default_root_window();
    int width=0,height=0;gdk_drawable_get_size(drawable,&width,&height);
    if(w){width=w->allocation.width;height=w->allocation.height;}
    auto pix = gdk_pixbuf_get_from_drawable(nullptr, drawable, nullptr, 0, 0, 0, 0,width,height);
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
void App::results_smoke_tick() {
    static std::string review_saved_bytes;
    auto saved_bytes=[&] {
        gchar* data=nullptr;gsize length=0;
        auto path=config_path_.substr(0,config_path_.find_last_of('/'))+"/state/session.json";
        if(!g_file_get_contents(path.c_str(),&data,&length,nullptr)) throw std::runtime_error("read smoke session");
        std::string bytes(data,length);g_free(data);return bytes;
    };
    auto check=[](bool ok,const char* what){if(!ok) throw std::runtime_error(what);};
    if(++smoke_wait_<20) return;
    smoke_wait_=0;
    auto press=[&](GtkWidget* root,const char* name) {
        auto control=find_control(root,name);check(control,"native review control exists");
        gtk_button_clicked(GTK_BUTTON(control));
    };
    auto capture_board=[&](const std::string& name) {
        auto panel=result_panel_;
        if(panel)gtk_widget_hide(panel);
        gtk_widget_queue_draw(canvas_);capture(window_,name);
        if(panel) {gtk_widget_show(panel);gtk_widget_queue_draw(panel);}
    };
    auto done=[&] {
        std::cout<<"native results "<<offline_smoke_<<" OK plies="<<offline_->record().moves.size()
            <<" reviewed="<<review_.evaluated()<<" FEN="<<offline_->board().fen()<<std::endl;
        gtk_widget_destroy(window_);
    };
    if(offline_smoke_=="review-fullscreen") {
        if(smoke_step_==0) {
            check(offline_->record().moves.size()==39 && current_result()->mate,"completed mate fullscreen fixture");
            review_saved_bytes=saved_bytes();show_review();request_fullscreen(true);smoke_step_=1;
        } else if(smoke_step_==1) {
            check(review_.error.empty(),review_.error.c_str());
            if(!fullscreen_.actual || !review_.complete())return;
            check((gdk_window_get_state(window_->window)&GDK_WINDOW_STATE_FULLSCREEN) && cell_==50 && bx_==200,
                  "WM-confirmed review fullscreen centered board");
            select_review(39);capture(window_,"review-fullscreen-mate.png");
            flip_board();select_review(2);capture(window_,"review-fullscreen-flipped.png");
            check(saved_bytes()==review_saved_bytes && !result_panel_ && !result_pending_,"fullscreen review save and result lifecycle");
            request_fullscreen(false);smoke_step_=2;
        } else {
            if(fullscreen_.actual)return;
            leave_review();check(saved_bytes()==review_saved_bytes && !review_.active(),"fullscreen review exit preserves save");
            done();
        }
        return;
    }
    if(offline_smoke_=="result-save-error") {
        if(smoke_step_==0) {
            Session s;s.moves={"f2f3","e7e5","g2g4","d8h4"};s.terminal="finished";
            check(offline_->replace(s),"finished game saved for write-failure fixture");offline_changed();smoke_step_=1;
        } else {
            check(getuid()!=0,"permission-denial fixture must run unprivileged");
            if(result_panel_)gtk_widget_destroy(result_panel_);
            auto directory=config_path_.substr(0,config_path_.find_last_of('/'))+"/state";
            auto moves=offline_->record().moves;bool was_flipped=flipped_;
            check(chmod(directory.c_str(),0500)==0,"deny only isolated smoke state writes");
            flip_board();chmod(directory.c_str(),0700);
            check(!message_.empty() && flipped_==was_flipped,"actual save failure retains board orientation");
            capture_board("result-save-error.png");
            check(displayed_status_==message_,"finished-game result must not hide save errors");
            flip_board();check(message_.empty() && flipped_!=was_flipped,"successful retry clears save error");
            check(store_->load()->moves==moves,"failed and successful flip preserve game history");done();
        }
        return;
    }
    if(offline_smoke_.rfind("result-",0)==0) {
        if(smoke_step_==0) {
            Session s;
            if(offline_smoke_=="result-stalemate") s.start_fen="7k/5Q2/6K1/8/8/8/8/8 b - - 0 1";
            else {s.mode="bot";s.human_white=offline_smoke_=="result-loss";s.moves={"f2f3","e7e5","g2g4","d8h4"};}
            s.terminal="finished";check(offline_->replace(s),"synthetic finished fixture saved");
            offline_changed();smoke_step_=1;
        } else if(smoke_step_==1) {
            check(result_panel_,"terminal transition opens result");
            auto expected=offline_smoke_=="result-stalemate"?"Ничья":offline_smoke_=="result-loss"?"Поражение":"Победа";
            check(current_result()->title==expected,"result identity");
            capture_board(offline_smoke_+"-board.png");capture(result_panel_,offline_smoke_+".png");
            auto button=gtk_dialog_get_widget_for_response(GTK_DIALOG(result_panel_),GTK_RESPONSE_CLOSE);
            gtk_button_clicked(GTK_BUTTON(button));smoke_step_=2;
        } else if(smoke_step_==2) {
            check(!result_panel_ && !offline_->engine_active(),"dismissal never reopens or restarts bot");
            show_menu(menu_);auto tops=gtk_window_list_toplevels();GtkWidget* result=nullptr;
            for(auto t=tops;t;t=t->next) {auto c=find_control(GTK_WIDGET(t->data),"Результат");if(c){result=c;break;}}
            g_list_free(tops);check(result,"completed game menu reopens result");gtk_button_clicked(GTK_BUTTON(result));
            check(result_panel_,"result reopened from native menu");done();
        }
        return;
    }
    if(offline_smoke_=="review-tactic" || offline_smoke_=="review-online") {
        if(smoke_step_==0) {
            Session s;s.start_fen="7k/8/5KQ1/8/8/8/8/8 w - - 0 1";s.moves={"g6h7"};s.terminal="resigned";
            check(offline_->replace(s),"synthetic tactic saved");show_review();smoke_step_=1;
            if(offline_smoke_=="review-online") {
                // Switch immediately; a fast engine may finish this short game before the next smoke tick.
                check(review_.active(),"analysis active before online starts");
                check(open_online("abcd1234","white"),"native online switch");smoke_step_=2;
            }
        } else if(smoke_step_==1) {
            check(review_.error.empty(),review_.error.c_str());if(!review_.complete())return;
            select_review(1);check(review_.quality(0)==Quality::Blunder,"real Stockfish queen blunder");
            capture(window_,"review-blunder.png");press(review_header_,"К доске");done();
        } else {
            check(!reviewing_ && !review_.active() && review_.reaped() && !offline_->engine_active(),"native online cancels and reaps both engines");
            check(!current_result(),"unconfirmed online cannot enable review");show_review();check(!reviewing_,"native live online review gate");
            capture(window_,"review-online-stopped.png");done();
        }
        return;
    }
    if(offline_smoke_=="review-restore") {
        check(offline_->record().moves.size()==39 && current_result()->mate,"restored actual 39-ply mate");
        if(smoke_step_==0)check(!result_panel_ && !offline_->engine_active(),"restore has no repeated modal or bot");
        if(smoke_step_++==0) {show_result();return;}
        capture(result_panel_,"restored-result.png");capture_board("restored-final-board.png");done();return;
    }
    if(smoke_step_==0) {
        check(offline_->record().moves.size()==38 && !current_result(),"original pre-mate fixture");
        smoke_click("d1");smoke_click("d7");check(offline_->record().moves.size()==39,"actual native Qd7 committed once");
        check(offline_->sans().back()=="Qd7#" && current_result()->title=="Победа","actual mate result");smoke_step_=1;
    } else if(smoke_step_==1) {
        if(result_pending_)return;
        check(result_panel_,"actual game opens result once");capture_board("mate-final-board.png");capture(result_panel_,"mate-win.png");
        auto button=gtk_dialog_get_widget_for_response(GTK_DIALOG(result_panel_),1);gtk_button_clicked(GTK_BUTTON(button));
        check(reviewing_ && review_.running() && !offline_->engine_active(),"native result opens separate analysis");
        review_saved_bytes=saved_bytes();
        press(review_header_,"Начало");check(review_ply_==0 && review_board_.fen()==Board().fen(),"review start board");
        press(review_header_,"Вперёд");check(review_ply_==1 && review_board_.at(square("d4"))=='P',"native next");
        press(review_header_,"Назад");check(review_ply_==0,"native previous");smoke_step_=2;
    } else if(smoke_step_==2 && review_.evaluated()>=3) {
        check(!review_.complete(),"partial native analysis");
        select_review(20);
        check(!review_.evaluations()[20] && !review_.quality(19),"unknown selected position and move");
        capture(window_,"review-pending-position.png");
        select_review(39);check(!review_.quality(38),"pending move has no invented quality");
        check(review_.summary(true).evaluated<review_.summary(true).total,"partial accuracy coverage");
        capture(window_,"review-partial.png");press(review_header_,"К доске");
        check(!reviewing_ && !review_.active() && offline_->record().moves.size()==39,"close cancels and preserves final game");
        check(offline_->board().outcome()=="Мат" && store_->load()->moves==offline_->record().moves,"save untouched by navigation");
        show_result();auto button=gtk_dialog_get_widget_for_response(GTK_DIALOG(result_panel_),1);gtk_button_clicked(GTK_BUTTON(button));
        check(review_.evaluated()>=3,"reopen preserves honest partial results");smoke_step_=3;
    } else if(smoke_step_==3) {
        check(review_.error.empty(),review_.error.c_str());
        if(!review_.complete())return;
        check(review_.quality(38)==Quality::Mate,"real Stockfish final mate badge");
        for(bool white:{true,false}) {
            auto s=review_.summary(white);
            check(s.evaluated==s.total && s.accuracy() && *s.accuracy()>=0 && *s.accuracy()<=100,"complete real player accuracy");
            std::cout<<(white?"White":"Black")<<" accuracy="<<*s.accuracy()<<" coverage="<<s.evaluated<<"/"<<s.total<<std::endl;
        }
        press(review_header_,"Конец");check(review_ply_==39 && review_board_.fen()==offline_->board().fen(),"native end final board");
        capture(window_,"review-mate.png");
        // Exercise actual move-list hit handling on a visible row.
        GdkEvent* e=gdk_event_new(GDK_BUTTON_PRESS);e->button.window=GDK_WINDOW(g_object_ref(canvas_->window));
        e->button.button=1;e->button.x=bx_+8*cell_+40;e->button.y=by_+42+14;
        int expected=review_scroll_+1;gtk_widget_event(canvas_,e);gdk_event_free(e);
        check(review_ply_==expected,"native annotated move selection");
        // Select the largest genuine outcome loss for an illustrative badge screenshot.
        int selected=1;
        for(size_t i=0;i<review_.game().moves.size();i++) if(review_.quality(i)==Quality::Blunder){selected=i+1;break;}
        select_review(selected);capture(window_,"review-quality.png");
        select_review(1);capture(window_,"review-white.png");
        select_review(2);capture(window_,"review-black.png");
        press(review_header_,"Сводка");
        auto tops=gtk_window_list_toplevels();
        for(auto t=tops;t;t=t->next) {
            auto w=GTK_WIDGET(t->data);
            if(GTK_IS_DIALOG(w) && std::string(gtk_window_get_title(GTK_WINDOW(w)))=="Сводка разбора") {
                capture(w,"review-summary.png");gtk_dialog_response(GTK_DIALOG(w),GTK_RESPONSE_CLOSE);break;
            }
        }
        g_list_free(tops);
        flip_board();check(saved_bytes()==review_saved_bytes,"review flip keeps save bytes");smoke_step_=4;
    } else if(smoke_step_==4) {
        check(flipped_!=offline_->record().flipped,"review display flipped independently");
        capture(window_,"review-flipped.png");
        gtk_window_resize(GTK_WINDOW(window_),640,400);smoke_step_=5;
    } else if(smoke_step_==5) {
        check(window_->allocation.width==640 && cell_<50,"native resized review");
        capture(window_,"review-resized.png");
        select_review(39);capture(window_,"review-resized-mate.png");
        gtk_window_resize(GTK_WINDOW(window_),800,480);smoke_step_=6;
    } else if(smoke_step_==6) {
        check(cell_==50 && bx_==200,"review restores centered 400px board");
        check(!mate_.active(monotonic_ms()) && !result_pending_ && !result_panel_,"review never replays mate explosion");
        press(review_header_,"К доске");
        check(saved_bytes()==review_saved_bytes && !review_.active(),"review navigation and flip preserve exact save bytes");
        check(flipped_==offline_->record().flipped,"return restores game orientation");
        capture(window_,"review-return.png");smoke_step_=7;
    } else if(smoke_step_==7) {
        check(!result_panel_ && !offline_->engine_active() && review_.reaped(),"dismissed result and analysis stay stopped");
        done();
    }
}
void App::offline_smoke_tick() {
    auto check = [](bool ok, const char* what) {if (!ok) throw std::runtime_error(what);};
    auto done = [&] {
        check(!offline_->engine_active() || offline_->record().mode == "bot", "engine offline boundary");
        std::cout << "native offline " << offline_smoke_ << " OK plies=" << offline_->record().moves.size()
                  << " FEN=" << offline_->board().fen() << std::endl;
        gtk_widget_destroy(window_);
    };
    if (++smoke_wait_ < 18) return;
    smoke_wait_ = 0;
    if (offline_smoke_ == "start") {
        if (smoke_step_ == 0) {
            check(start_panel_ != nullptr, "native start screen");
            for (auto name : {"Играть со Stockfish", "Локальная партия (двое)", "Lichess", "Оформление", "Обновления"})
                check(find_control(start_panel_, name) != nullptr, "native start screen button");
            auto download = find_control(start_panel_, "start-download-stockfish");
            check(download && gtk_widget_get_sensitive(download), "active Stockfish download button");
            capture(start_panel_, "native-start-screen.png");
            gtk_button_clicked(GTK_BUTTON(find_control(start_panel_, "Локальная партия (двое)")));
            smoke_step_ = 1;
        } else {
            check(offline_->record().mode == "local" && !start_panel_, "start screen local game");
            capture(window_, "native-start-local.png");
            done();
        }
    } else if (offline_smoke_ == "setup" || offline_smoke_ == "thinking" || offline_smoke_ == "crash-thinking" || offline_smoke_ == "black") {
        if (smoke_step_ == 0) {
            check(offline_->record().moves.empty(), "smoke must start in isolated empty state");
            bot_dialog();auto tops = gtk_window_list_toplevels();GtkWidget* dialog = nullptr;
            for (auto t = tops; t; t = t->next) if (find_control(GTK_WIDGET(t->data), "bot-level")) {dialog = GTK_WIDGET(t->data);break;}
            g_list_free(tops);check(dialog, "native bot dialog");
            auto color = find_control(dialog, "bot-color"), level = find_control(dialog, "bot-level");
            gtk_combo_box_set_active(GTK_COMBO_BOX(color), offline_smoke_ == "black" ? 1 : 0);
            gtk_combo_box_set_active(GTK_COMBO_BOX(level), (offline_smoke_ == "thinking" || offline_smoke_ == "crash-thinking") ? 7 : 2);
            capture(dialog, "native-bot-config.png");gtk_dialog_response(GTK_DIALOG(dialog), GTK_RESPONSE_ACCEPT);
            check(offline_->record().mode == "bot", "native bot binding");
            if (offline_smoke_ != "black") {
                smoke_click("e2");smoke_click("e4");
                check(offline_->record().moves.size() == 1, "human move durable before search");
                check(store_->load()->moves == offline_->record().moves, "saved human move");
            } else {smoke_click("e2");check(selected_ == -1, "human cannot move bot pieces");}
            smoke_step_ = 1;
        } else if (offline_smoke_ == "thinking" || offline_smoke_ == "crash-thinking") {
            if (offline_->engine_searching()) {
                check(store_->load()->moves.size() == 1, "thinking save contains no speculative move");
                capture(window_, "native-bot-thinking.png");
                if (offline_smoke_ == "crash-thinking") {
                    std::cout << "native crash: human move durable, engine searching; SIGKILL without destructors" << std::endl;
                    kill(getpid(), SIGKILL);
                }
                done();
            }
        } else if (offline_->record().moves.size() == (offline_smoke_ == "black" ? 1u : 2u)) {
            check(offline_->error.empty(), "real Stockfish reply");
            check(store_->load()->moves == offline_->record().moves, "saved real engine reply");
            animation_.finish();capture(window_, "native-bot.png");done();
        }
    } else if (offline_smoke_ == "resume" || offline_smoke_ == "resume-thinking" || offline_smoke_ == "resume-crash" || offline_smoke_ == "resume-black") {
        if (smoke_step_ == 0) {
            size_t expected = offline_smoke_ == "resume" ? 2 : 1;
            check(offline_->record().mode == "bot" && offline_->record().moves.size() == expected, "restored real history");
            check(offline_->record().human_white == (offline_smoke_ != "resume-black"), "restored human side");
            check(flipped_ == offline_->record().flipped, "restored orientation");
            capture(window_, "native-bot-restored.png");
            if (offline_smoke_ != "resume-thinking" && offline_smoke_ != "resume-crash") {
                auto u = offline_->board().legal().front().uci();
                smoke_click(u.substr(0, 2));smoke_click(u.substr(2, 2));
                check(offline_->record().moves.size() == expected + 1, "native restored human input");
            }
            smoke_step_ = 1;
        } else if (offline_->record().moves.size() == (offline_smoke_ == "resume" ? 4u : offline_smoke_ == "resume-black" ? 3u : 2u)) {
            check(store_->load()->moves == offline_->record().moves, "restored game fresh reply saved");
            animation_.finish();capture(window_, "native-bot-continued.png");done();
        }
    } else if (offline_smoke_ == "online") {
        if (smoke_step_ == 0) {
            Session s;s.mode = "bot";s.human_white = false;s.engine.level = 8;
            check(offline_->replace(s), "online boundary initial bot");smoke_step_ = 1;
        } else if (smoke_step_ == 1 && offline_->engine_searching()) {
            check(open_online("abcd1234", "white"), "online switch saves metadata");smoke_step_ = 2;
        } else if (smoke_step_ == 2) {
            check(!offline_->engine_active() && offline_->record().moves.empty(), "online suppresses stale engine result");
            check(client_.pending_move.empty(), "engine cannot submit Board move");
            check(store_->load()->mode == "online", "online stores only reconnect identity");
            capture(window_, "native-online-engine-stopped.png");done();
        }
    } else if (offline_smoke_ == "engines-download") {
        auto combo_text=[&](GtkWidget* w) {
            gchar* t=gtk_combo_box_get_active_text(GTK_COMBO_BOX(w));
            std::string s=t?t:"";g_free(t);return s;
        };
        if (smoke_step_ == 0) {
            check(engine_store_ != nullptr, engine_store_error_.c_str());
            check(offline_->record().moves.empty(), "smoke must start in isolated empty state");
            show_start_screen();
            check(start_panel_ != nullptr, "native start screen");
            auto button=find_control(start_panel_,"start-download-stockfish");
            check(button && gtk_widget_get_sensitive(button), "active Stockfish download button");
            capture(start_panel_,"native-start-download.png");
            gtk_button_clicked(GTK_BUTTON(button));
            check(engines_dialog_ && !start_panel_, "download dialog from start screen");
            smoke_step_=1;
        } else if (smoke_step_ == 1) {
            check(engine_store_ != nullptr, engine_store_error_.c_str());
            if (engine_store_->busy()) return;
            check(engine_store_->state() == EngineStoreState::Ready, engine_store_->message().c_str());
            check(engine_store_->versions().size() == 3, "fixture manifest versions");
            check(engines_dialog_ && engines_combo_, "native engine dialog");
            auto combo=find_control(engines_dialog_,"engine-version");
            check(combo && gtk_combo_box_get_active(GTK_COMBO_BOX(combo))==0, "newest version selected");
            check(combo_text(combo).find("17.1")==0, "newest version listed");
            auto download=find_control(engines_dialog_,"Скачать");
            check(download && gtk_widget_get_sensitive(download), "download action enabled");
            capture(engines_dialog_,"native-engine-versions.png");
            gtk_button_clicked(GTK_BUTTON(download));
            smoke_step_=2;
        } else if (smoke_step_ == 2) {
            check(engine_store_ != nullptr, engine_store_error_.c_str());
            if (engine_store_->busy()) return;
            check(engines_downloaded_, "fixture engine download completed");
            check(engine_store_->selected()=="17.1", "downloaded version selected");
            auto exe=engine_store_->executable();
            struct stat st{};
            check(!exe.empty() && stat(exe.c_str(),&st)==0 && S_ISREG(st.st_mode) && (st.st_mode&0111), "engine executable installed");
            gchar* data=nullptr;gsize len=0;
            check(g_file_get_contents(exe.c_str(),&data,&len,nullptr),"read engine fixture");
            std::string bytes(data,len);g_free(data);
            check(bytes=="#!/bin/sh\necho stockfish 17.1 amd64\n", "verified engine bytes");
            check(Uci::discover()==exe, "discover finds downloaded engine before system");
            check(engines_status_ && std::string(gtk_label_get_text(GTK_LABEL(engines_status_)))=="Готово", "ready status");
            auto combo=find_control(engines_dialog_,"engine-version");
            check(combo_text(combo).find("установлена")!=std::string::npos, "installed mark");
            capture(engines_dialog_,"native-engine-ready.png");
            auto close=find_control(engines_dialog_,"Закрыть");
            check(close, "close action");
            gtk_button_clicked(GTK_BUTTON(close));
            smoke_step_=3;
        } else if (smoke_step_ == 3) {
            check(!engines_dialog_, "download dialog closed");
            bot_dialog();
            auto tops=gtk_window_list_toplevels();GtkWidget* dialog=nullptr;
            for(auto t=tops;t;t=t->next) if(find_control(GTK_WIDGET(t->data),"bot-level")){dialog=GTK_WIDGET(t->data);break;}
            g_list_free(tops);
            check(dialog,"native bot dialog");
            auto version=find_control(dialog,"bot-version");
            check(version && gtk_combo_box_get_active(GTK_COMBO_BOX(version))==1, "downloaded version preselected");
            check(combo_text(version)=="17.1", "downloaded version label");
            auto exe=engine_store_->executable();
            auto chooser=find_control(dialog,"bot-executable");
            check(chooser,"native executable chooser");
            gchar* fn=gtk_file_chooser_get_filename(GTK_FILE_CHOOSER(chooser));
            std::string path=fn?fn:"";g_free(fn);
            check(path==exe,"executable field matches downloaded version");
            gtk_combo_box_set_active(GTK_COMBO_BOX(find_control(dialog,"bot-color")),0);
            gtk_combo_box_set_active(GTK_COMBO_BOX(find_control(dialog,"bot-level")),1);
            capture(dialog,"native-bot-downloaded-engine.png");
            gtk_dialog_response(GTK_DIALOG(dialog),GTK_RESPONSE_ACCEPT);
            check(offline_->record().mode=="bot", "bot game uses downloaded engine");
            check(offline_->record().engine.executable==exe, "chosen executable saved");
            auto saved=store_->load();
            check(saved && saved->engine.executable==exe, "session stores downloaded path");
            done();
        }
    } else throw std::runtime_error("Unknown offline smoke stage");
    if (!offline_->error.empty()) throw std::runtime_error(offline_->error);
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
        check(offline_->sans().size() == size_t(smoke_step_), "legal move committed exactly once");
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
        check(offline_->sans().size() == 6, "illegal move rejected");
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
        Session special; special.start_fen = "4k3/P7/8/8/8/8/8/4K3 w - - 0 1";
        check(offline_->replace(special), "promotion session persisted");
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
        check(offline_->board().at(56) == 'N', "native promotion picker underpromotion");
        local_game();
        smoke_click("e2");
        smoke_click("e4");
        smoke_click("e7");
        smoke_click("e5");
        check(offline_->sans().size() == 2 && animation_.move.from == 52,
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
