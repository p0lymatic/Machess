#pragma once
#include "client.hpp"
#include "updater.hpp"
#include "engine_store.hpp"
#include "offline.hpp"
#include "review.hpp"
#include "result.hpp"
#include "input.hpp"
#include <functional>
#include <memory>
#include <cairo.h>
#include <gtk/gtk.h>
#include <map>
namespace machess {
class App {
    GtkWidget *window_ = nullptr, *canvas_ = nullptr, *title_ = nullptr, *menu_ = nullptr,
              *appearance_ = nullptr, *preview_ = nullptr, *lobby_ = nullptr, *lobby_box_ = nullptr,
              *lobby_status_ = nullptr;
    GtkWidget *result_panel_=nullptr, *review_header_=nullptr, *normal_header_=nullptr,
              *start_panel_=nullptr;
    std::unique_ptr<Updater> updater_;
    std::string updater_error_, updates_smoke_session_;
    GtkWidget *updates_=nullptr, *updates_status_=nullptr, *updates_progress_=nullptr,
              *updates_check_=nullptr, *updates_download_=nullptr, *updates_install_=nullptr,
              *updates_cancel_=nullptr;
    void show_updates();
    void updates_tick();
    void updates_smoke_tick();
    std::unique_ptr<EngineStore> engine_store_;
    std::string engine_store_error_;
    GtkWidget *engines_dialog_=nullptr, *engines_hint_=nullptr, *engines_combo_=nullptr,
              *engines_status_=nullptr, *engines_progress_=nullptr, *engines_download_=nullptr,
              *engines_cancel_=nullptr, *engines_retry_=nullptr, *engines_play_=nullptr,
              *engines_path_=nullptr;
    GtkWidget *bot_dialog_=nullptr, *bot_version_=nullptr, *bot_exe_=nullptr;
    std::vector<std::string> engines_combo_versions_, bot_versions_;
    std::string engines_combo_signature_, engines_download_version_, engines_error_note_;
    bool engines_missing_=false, engines_downloaded_=false, engines_need_check_=false,
         bot_manual_=false, bot_updating_=false;
    std::function<void()> engines_on_installed_;
    void show_engine_download(bool missing, std::function<void()> on_installed = {});
    void engines_tick();
    void refresh_engines_combo(const std::string& prefer = {});
    void refresh_bot_versions(const std::string& prefer = {});
    bool engine_available() const;
    Review review_;
    Board review_board_;
    std::vector<std::string> review_sans_;
    bool reviewing_=false;
    int review_ply_=0, review_scroll_=0;
    std::string result_seen_, displayed_status_;
    BoardInput keyboard_;
    FullscreenState fullscreen_;
    std::string key_feedback_;
    bool can_input() const;
    bool modal_open() const;
    bool board_key(GdkEventKey*);
    bool window_key(GdkEventKey*);
    void toggle_fullscreen();
    void request_fullscreen(bool);
    void draw_keyboard(cairo_t*);
    void input_smoke_tick();
    void smoke_key(GtkWidget*, guint, GdkModifierType state=GdkModifierType(0));
    Config config_;
    std::string config_path_, message_, lobby_signature_;
    Client client_;
    std::unique_ptr<SessionStore> store_;
    std::unique_ptr<Offline> offline_;
    std::string offline_smoke_;
    std::optional<Move> last_;
    Animation animation_, preview_animation_;
    Board preview_board_;
    MateAnimation mate_;
    bool mate_armed_=false, mate_move_=false, result_pending_=false;
    std::map<std::string, std::vector<cairo_surface_t*>> shards_;
    void cache_shards();
    void draw_mate(cairo_t*, char, double, double, double, double, double, double, int64_t);
    void cancel_mate();
    void motion_smoke_tick();
    void burst_render_smoke();
    bool online_ = false, flipped_ = false;
    int selected_ = -1, move_scroll_ = 0;
    std::map<std::string, cairo_surface_t *> assets_;
    double bx_ = 200, by_ = 20, cell_ = 50;
    guint timer_ = 0, smoke_timeout_ = 0;
    bool smoke_ = false;
    int smoke_step_ = 0, smoke_wait_ = 0;
    bool smoke_burst_setup_=false;
    std::string screenshot_dir_;
    int smoke_result_ = 0;
    const Board &board() const { return reviewing_ ? review_board_ : online_ && client_.game.loaded ? client_.game.board : offline_->board(); }
    const std::vector<std::string> &notation() const {
        return online_ && client_.game.loaded ? client_.game.sans : offline_->sans();
    }
    void text(cairo_t *, const std::string &, double, double, double, const std::string &,
              double width = 0, bool bold = false);
    void draw(cairo_t *, int, int);
    std::optional<Result> current_result() const;
    std::string result_signature() const;
    void sync_result();
    void show_result();
    void install_review_header(GtkWidget*);
    void show_review();
    void leave_review();
    void select_review(int);
    void draw_review(cairo_t*, int, int);
    void draw_badge(cairo_t*, Quality, double, double, double);
    void results_smoke_tick();
    void draw_board(cairo_t *, const Board &, double, double, double, bool, const Animation &, int,
                    const std::optional<Move> &);
    void piece(cairo_t *, char, double, double, double, double = 1, double = 1);
    void click(int square, char promotion=0);
    void handle_move(Move);
    void update();
    void local_game();
    void bot_dialog(bool configure = false);
    void offline_changed();
    bool open_online(const std::string& id, const std::string& color);
    void flip_board();
    void offline_smoke_tick();
    void show_menu(GtkWidget *);
    void show_start_screen();
    void start_stockfish();
    void show_appearance();
    void show_lobby();
    void rebuild_lobby();
    void login_file();
    void profile(bool white);
    void present_panel(GtkWidget *widget);
    void save_config();
    void report(const std::string &);
    bool confirm(const std::string &);
    GtkWidget *action(const char *label, std::function<void()> callback);
    void capture(GtkWidget *, const std::string &);
    void smoke_tick();
    void smoke_click(const std::string &);
    static gboolean expose(GtkWidget *, GdkEventExpose *, gpointer);
    static gboolean button(GtkWidget *, GdkEventButton *, gpointer);
    static gboolean tick(gpointer);

  public:
    App(bool smoke, std::string screenshots, std::string token_file,
        std::string offline_smoke = {}, std::string smoke_state = {});
    ~App();
    int run();
};
} // namespace machess
