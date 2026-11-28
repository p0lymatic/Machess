#include "ui.hpp"
#include <gdk/gdkkeysyms.h>
#include <algorithm>
#include <iostream>
#include <stdexcept>
namespace machess {
namespace {
GtkWidget* find_entry(GtkWidget* root) {
    if(GTK_IS_ENTRY(root) && !GTK_IS_SPIN_BUTTON(root) && gtk_widget_get_visible(root))return root;
    if(!GTK_IS_CONTAINER(root))return nullptr;
    auto children=gtk_container_get_children(GTK_CONTAINER(root));GtkWidget* found=nullptr;
    for(auto c=children;c && !found;c=c->next)found=find_entry(GTK_WIDGET(c->data));
    g_list_free(children);return found;
}
GtkWidget* find_button(GtkWidget* root,const std::string& name) {
    if(GTK_IS_BUTTON(root) && gtk_button_get_label(GTK_BUTTON(root)) && name==gtk_button_get_label(GTK_BUTTON(root)))return root;
    if(!GTK_IS_CONTAINER(root))return nullptr;
    auto children=gtk_container_get_children(GTK_CONTAINER(root));GtkWidget* found=nullptr;
    for(auto c=children;c && !found;c=c->next)found=find_button(GTK_WIDGET(c->data),name);
    g_list_free(children);return found;
}
}
bool App::modal_open() const {
    auto grab=gtk_grab_get_current();
    if(grab && gtk_widget_get_toplevel(grab)!=window_)return true;
    auto tops=gtk_window_list_toplevels();bool found=false;
    for(auto t=tops;t && !found;t=t->next) {
        auto w=GTK_WINDOW(t->data);
        if(!gtk_widget_get_visible(GTK_WIDGET(w)) || !gtk_window_get_modal(w))continue;
        for(auto parent=gtk_window_get_transient_for(w);parent;parent=gtk_window_get_transient_for(parent))
            if(GTK_WIDGET(parent)==window_){found=true;break;}
    }
    g_list_free(tops);return found;
}
bool App::can_input() const {
    return !reviewing_ && !modal_open() && (online_?client_.can_play():offline_->can_human());
}
void App::request_fullscreen(bool state) {
    fullscreen_.requested=state;
    if(state)gtk_window_fullscreen(GTK_WINDOW(window_));else gtk_window_unfullscreen(GTK_WINDOW(window_));
}
void App::toggle_fullscreen() {request_fullscreen(!fullscreen_.actual);}
bool App::window_key(GdkEventKey* e) {
    if(modal_open())return false;
    bool control=e->state&GDK_CONTROL_MASK;
    bool other=e->state&(GDK_MOD1_MASK|GDK_SUPER_MASK|GDK_META_MASK);
    if(!other && ((control && (e->keyval==GDK_Return || e->keyval==GDK_KP_Enter)) ||
        (!control && (e->keyval==GDK_F11 || e->keyval==GDK_F6)))) {
        toggle_fullscreen();return true;
    }
    if(e->keyval==GDK_Escape && !control && !other && gtk_window_get_focus(GTK_WINDOW(window_))!=canvas_) {
        if(selected_>=0 || !keyboard_.buffer.empty()) {selected_=-1;keyboard_.escape();key_feedback_.clear();update();return true;}
        if(!reviewing_ && (fullscreen_.actual || fullscreen_.requested)){request_fullscreen(false);return true;}
    }
    return false;
}
bool App::board_key(GdkEventKey* e) {
    if(gtk_window_get_focus(GTK_WINDOW(window_))!=canvas_ || modal_open())return false;
    if(e->state&(GDK_CONTROL_MASK|GDK_MOD1_MASK|GDK_SUPER_MASK|GDK_META_MASK))return false;
    if(reviewing_) {
        if(e->keyval==GDK_Left)select_review(review_ply_-1);
        else if(e->keyval==GDK_Right)select_review(review_ply_+1);
        else if(e->keyval==GDK_Home)select_review(0);
        else if(e->keyval==GDK_End)select_review(review_.game().moves.size());
        else if(e->keyval==GDK_Escape)leave_review();else return false;
        return true;
    }
    switch(e->keyval) {
    case GDK_Escape: {
        bool clear=keyboard_.escape() || selected_>=0;
        selected_=-1;key_feedback_.clear();
        if(!clear && (fullscreen_.actual || fullscreen_.requested))request_fullscreen(false);
        else if(!clear)keyboard_.visible=false;
        break;
    }
    case GDK_BackSpace:keyboard_.backspace();key_feedback_.clear();break;
    case GDK_Left:keyboard_.arrow(-1,0,flipped_);key_feedback_.clear();break;
    case GDK_Right:keyboard_.arrow(1,0,flipped_);key_feedback_.clear();break;
    case GDK_Up:keyboard_.arrow(0,-1,flipped_);key_feedback_.clear();break;
    case GDK_Down:keyboard_.arrow(0,1,flipped_);key_feedback_.clear();break;
    case GDK_Return:case GDK_KP_Enter: {
        auto cmd=keyboard_.enter();key_feedback_.clear();
        if(cmd.kind==BoardCommand::Invalid){key_feedback_="Неверный ввод";break;}
        if(!can_input()){key_feedback_="Ход недоступен";break;}
        if(cmd.kind==BoardCommand::Square)click(cmd.to);
        else {
            // Validate the whole command before changing selection or invoking submission.
            bool legal=false;
            for(auto m:board().legal())if(m.from==cmd.from && m.to==cmd.to && (!cmd.promotion || m.promotion==cmd.promotion))legal=true;
            if(!legal){key_feedback_="Недопустимый ход";break;}
            selected_=cmd.from;click(cmd.to,cmd.promotion);
        }
        break;
    }
    default: {
        auto ch=gdk_keyval_to_unicode(e->keyval);
        if(ch<32 || ch>126)return false; // Tab/ShiftTab and GTK navigation remain native.
        keyboard_.type(char(ch));key_feedback_.clear();break;
    }
    }
    update();return true;
}
void App::draw_keyboard(cairo_t* cr) {
    if(keyboard_.visible && gtk_window_get_focus(GTK_WINDOW(window_))==canvas_) {
        int sq=keyboard_.cursor;
        double x=bx_+(flipped_?7-sq%8:sq%8)*cell_,y=by_+(flipped_?sq/8:7-sq/8)*cell_;
        cairo_save(cr);
        cairo_rectangle(cr,x+3,y+3,cell_-6,cell_-6);cairo_set_source_rgb(cr,.08,.08,.08);cairo_set_line_width(cr,4);cairo_stroke(cr);
        cairo_rectangle(cr,x+3,y+3,cell_-6,cell_-6);cairo_set_source_rgb(cr,.94,.94,.90);cairo_set_line_width(cr,1.5);
        double dash[2]={4,3};cairo_set_dash(cr,dash,2,0);cairo_stroke(cr);cairo_restore(cr);
    }
    std::string feedback=!keyboard_.buffer.empty()?keyboard_.buffer:!key_feedback_.empty()?key_feedback_:keyboard_.visible?coord(keyboard_.cursor):"";
    if(!feedback.empty())text(cr,feedback,16,by_+cell_*8+5,12,config_.accent,bx_-40);
}

void App::smoke_key(GtkWidget* target,guint key,GdkModifierType state) {
    for(auto type:{GDK_KEY_PRESS,GDK_KEY_RELEASE}) {
        auto e=gdk_event_new(type);e->key.window=GDK_WINDOW(g_object_ref(target->window));
        e->key.send_event=TRUE;e->key.keyval=key;e->key.state=state;e->key.time=GDK_CURRENT_TIME;
        GdkKeymapKey* codes=nullptr;int count=0;
        if(gdk_keymap_get_entries_for_keyval(gdk_keymap_get_default(),key,&codes,&count) && count) {
            e->key.hardware_keycode=codes[0].keycode;e->key.group=codes[0].group;
        }
        g_free(codes);
        auto unicode=gdk_keyval_to_unicode(key);char utf8[8]{};
        e->key.length=unicode?g_unichar_to_utf8(unicode,utf8):0;e->key.string=g_strndup(utf8,e->key.length);
        gtk_widget_event(target,e);gdk_event_free(e);
    }
}
void App::input_smoke_tick() {
    auto check=[](bool ok,const char* what){if(!ok)throw std::runtime_error(what);};
    if(++smoke_wait_<12)return;
    smoke_wait_=0;
    auto key=[&](guint k,GdkModifierType mod=GdkModifierType(0)){smoke_key(window_,k,mod);};
    auto type=[&](const std::string& s){for(char c:s)key(gdk_unicode_to_keyval(c));};
    auto enter=[&](const std::string& s){type(s);key(GDK_Return);};
    auto done=[&]{std::cout<<"native input "<<offline_smoke_<<" OK actual_fullscreen="<<fullscreen_.actual<<" plies="<<offline_->record().moves.size()<<"\n";gtk_widget_destroy(window_);};
    static std::string save_before_fullscreen;
    auto saved_bytes=[&] {
        auto path=config_path_.substr(0,config_path_.find_last_of('/'))+"/state/session.json";
        gchar* data=nullptr;gsize size=0;check(g_file_get_contents(path.c_str(),&data,&size,nullptr),"read actual smoke save");
        std::string result(data,size);g_free(data);return result;
    };
    if(offline_smoke_=="keyboard") {
        if(smoke_step_==0) {
            local_game();config_.motion="off";gtk_widget_grab_focus(canvas_);
            key(GDK_E,GDK_SHIFT_MASK);key(GDK_2);check(selected_==-1 && offline_->record().moves.empty(),"typing never selects or moves");
            key(GDK_Return);check(selected_==square("e2"),"native e2 Enter selection");
            type("e4");capture(window_,"keyboard-typed.png");key(GDK_KP_Enter);
            check(offline_->record().moves==std::vector<std::string>{"e2e4"},"native keypad Enter destination");
            auto saved=store_->load()->moves;
            enter("e7e4");enter("e9");enter("e7e5nn");check(store_->load()->moves==saved,"illegal and malformed input is atomic");
            enter("e7e5");check(offline_->record().moves.size()==2,"native complete move shortcut");
            type("g2");key(GDK_BackSpace);type("1");key(GDK_Return);check(selected_==6,"native Backspace edits coordinates");
            type("f");key(GDK_Escape);check(selected_==-1 && keyboard_.buffer.empty() && offline_->record().moves.size()==2,"Escape clears without undo");
            local_game();enter("e2");key(GDK_Up);key(GDK_Up);capture(window_,"keyboard-cursor.png");key(GDK_Return);
            check(offline_->record().moves==std::vector<std::string>{"e2e4"},"native arrows use same legal selection");
            local_game();if(!flipped_)flip_board();enter("e2");key(GDK_Down);key(GDK_Down);key(GDK_Return);
            check(offline_->record().moves==std::vector<std::string>{"e2e4"},"native flipped visual directions");
            keyboard_.cursor=0;key(GDK_Right);check(keyboard_.cursor==0,"native flipped edge clamp");capture(window_,"keyboard-flipped.png");
            local_game();if(flipped_)flip_board();
            // A native entry in a modal gets its own events; board handlers stay idle.
            auto d=gtk_dialog_new_with_buttons("Поле",GTK_WINDOW(window_),GTK_DIALOG_MODAL,"Закрыть",GTK_RESPONSE_CLOSE,nullptr);
            auto entry=gtk_entry_new();gtk_box_pack_start(GTK_BOX(GTK_DIALOG(d)->vbox),entry,TRUE,TRUE,0);
            gtk_widget_show_all(d);gtk_widget_grab_focus(entry);
            smoke_key(d,GDK_e);smoke_key(d,GDK_2);smoke_key(d,GDK_BackSpace);smoke_key(d,GDK_4);
            smoke_key(d,GDK_Return,GDK_CONTROL_MASK);smoke_key(d,GDK_F11);
            check(std::string(gtk_entry_get_text(GTK_ENTRY(entry)))=="e4" && keyboard_.buffer.empty() && selected_==-1 && !fullscreen_.requested,"native entry/dialog focus isolation");
            // Even a directly delivered board event is rejected while a modal grab is active.
            smoke_key(canvas_,GDK_e);check(keyboard_.buffer.empty(),"modal cannot enter board moves");
            gtk_widget_destroy(d);
            for(bool color:{true,false}) {
                GtkWidget* dialog=color?gtk_color_selection_dialog_new("Цвет"):
                    gtk_file_chooser_dialog_new("Файл",GTK_WINDOW(window_),GTK_FILE_CHOOSER_ACTION_SAVE,"Закрыть",GTK_RESPONSE_CANCEL,nullptr);
                gtk_window_set_transient_for(GTK_WINDOW(dialog),GTK_WINDOW(window_));gtk_window_set_modal(GTK_WINDOW(dialog),TRUE);
                gtk_widget_show_all(dialog);auto field=find_entry(dialog);check(field,"native color/file entry");
                gtk_entry_set_text(GTK_ENTRY(field),"");gtk_widget_grab_focus(field);
                smoke_key(dialog,GDK_e);smoke_key(dialog,GDK_2);smoke_key(dialog,GDK_F11);
                check(std::string(gtk_entry_get_text(GTK_ENTRY(field)))=="e2" && keyboard_.buffer.empty() && !fullscreen_.requested && offline_->record().moves.empty(),"native color/file chooser focus isolation");
                gtk_widget_destroy(dialog);
            }
            gtk_widget_grab_focus(canvas_);
            key(GDK_Tab);check(gtk_window_get_focus(GTK_WINDOW(window_))!=canvas_,"Tab keeps native focus navigation");
            gtk_widget_grab_focus(canvas_);key(GDK_Up);type("e4");
            gtk_window_resize(GTK_WINDOW(window_),640,400);smoke_step_=1;return;
        }
        if(smoke_step_==1) {
            check(canvas_->allocation.width==640 && cell_*8<=canvas_->allocation.height-36,"resized input board remains square and bounded");
            capture(window_,"keyboard-resized.png");keyboard_.reset();key_feedback_.clear();
            gtk_window_resize(GTK_WINDOW(window_),800,480);
            Session s;s.start_fen="4k3/P7/8/8/8/8/8/4K3 w - - 0 1";
            check(offline_->replace(s),"promotion fixture");enter("a7a8n");
            check(board().at(56)=='N' && offline_->record().moves.size()==1,"shortcut explicit underpromotion");
            check(offline_->replace(s),"picker fixture");
            g_timeout_add(80,+[](gpointer p)->gboolean {
                auto a=static_cast<App*>(p);auto tops=gtk_window_list_toplevels();
                for(auto t=tops;t;t=t->next)if(GTK_IS_DIALOG(t->data) && gtk_window_get_title(GTK_WINDOW(t->data)) && std::string(gtk_window_get_title(GTK_WINDOW(t->data)))=="Превращение") {
                    auto d=GTK_WIDGET(t->data);auto n=gtk_dialog_get_widget_for_response(GTK_DIALOG(d),'r');
                    gtk_widget_grab_focus(n);a->smoke_key(d,GDK_Return);
                }
                g_list_free(tops);return FALSE;
            },this);
            enter("a7a8");check(board().at(56)=='R',"native picker activated by keyboard underpromotion");
            s=Session();s.mode="bot";s.human_white=false;check(offline_->replace(s),"bot-side fixture");
            enter("e2e4");check(offline_->record().moves.empty(),"keyboard never plays bot side");
            s=Session();s.moves={"f2f3","e7e5","g2g4","d8h4"};s.terminal="finished";check(offline_->replace(s),"ended fixture");
            enter("e1e2");check(offline_->record().moves.size()==4,"ended guard");
            show_review();key(GDK_Home);check(review_ply_==0,"review Home regression");
            key(GDK_Right);check(review_ply_==1,"review Right regression");key(GDK_Left);check(review_ply_==0,"review Left regression");
            enter("e2e4");check(review_ply_==0 && keyboard_.buffer.empty(),"review never parses live coordinates");
            key(GDK_End);check(review_ply_==4,"review End regression");capture(window_,"keyboard-review.png");key(GDK_Escape);
            check(!reviewing_ && store_->load()->moves.size()==4,"review Escape preserves game");
            local_game();online_=true;client_.authenticated=true;client_.game_ready=true;client_.account_id="me";
            client_.game=Game();client_.game.loaded=true;client_.game.status="started";client_.game.white_id="me";client_.game.black_id="other";
            client_.pending_move="e2e4";enter("d2d4");
            check(client_.pending_move=="e2e4" && client_.game.moves.empty() && offline_->record().moves.empty(),"online pending prevents duplicate submission");
            client_.pending_move.clear();client_.game.white_id="other";client_.game.black_id="me";enter("e2e4");
            check(client_.pending_move.empty() && client_.game.moves.empty(),"online other-turn guard");
            show_review();check(!reviewing_ && !review_.active() && !offline_->engine_active(),"live online keyboard cannot analyze");
            online_=false;client_.authenticated=false;local_game();done();return;
        }
    }
    if(offline_smoke_=="fullscreen-request") {
        if(smoke_step_++==0){key(GDK_F11);return;}
        check(!fullscreen_.actual && !(gdk_window_get_state(window_->window)&GDK_WINDOW_STATE_FULLSCREEN),"bare Xvfb request must not become guessed fullscreen");
        check(!Config::load(config_path_).fullscreen,"unconfirmed request not persisted");done();return;
    }
    if(offline_smoke_=="fullscreen") {
        auto state=bool(gdk_window_get_state(window_->window)&GDK_WINDOW_STATE_FULLSCREEN);
        if(smoke_step_==0) {
            local_game();save_before_fullscreen=saved_bytes();gtk_widget_grab_focus(canvas_);show_menu(menu_);
            auto tops=gtk_window_list_toplevels();GtkWidget* button=nullptr;
            for(auto t=tops;t && !button;t=t->next)button=find_button(GTK_WIDGET(t->data),"На весь экран");
            g_list_free(tops);
            check(button,"pointer fullscreen menu entry");gtk_button_clicked(GTK_BUTTON(button));smoke_step_=1;return;
        }
        if(smoke_step_==1) {
            if(!fullscreen_.actual)return;
            check(state && Config::load(config_path_).fullscreen,"actual WM state event and persisted preference");
            check(window_->allocation.width==800 && window_->allocation.height==480 && cell_==50 && bx_==200,"actual 800x480 fullscreen layout");
            std::cout<<"native WM confirmed fullscreen event + GDK state, content="<<window_->allocation.width<<"x"<<window_->allocation.height<<" board="<<cell_*8<<"\n";
            check(saved_bytes()==save_before_fullscreen,"fullscreen does not rewrite autosave");
            capture(window_,"fullscreen-wm.png");enter("e2");type("e");key(GDK_Escape);
            check(fullscreen_.actual && selected_==-1 && keyboard_.buffer.empty(),"Escape selection priority before fullscreen");
            key(GDK_Return,GDK_CONTROL_MASK);smoke_step_=2;return;
        }
        if(smoke_step_==2) {
            if(fullscreen_.actual)return;
            check(!state && !Config::load(config_path_).fullscreen && offline_->record().moves.empty(),"Ctrl Enter exits without move or save change");
            key(GDK_F11);smoke_step_=3;return;
        }
        if(smoke_step_==3) {
            if(!fullscreen_.actual)return;
            key(GDK_Escape);smoke_step_=4;return;
        }
        if(smoke_step_==4) {
            if(fullscreen_.actual)return;
            key(GDK_F6);smoke_step_=5;return;
        }
        if(smoke_step_==5) {
            if(!fullscreen_.actual)return;
            show_menu(menu_);smoke_step_=6;return;
        }
        if(smoke_step_==6) {
            // Allow the separate WM to map/raise the transient before a real X11 click.
            auto tops=gtk_window_list_toplevels();GtkWidget* button=nullptr;
            for(auto t=tops;t && !button;t=t->next)button=find_button(GTK_WIDGET(t->data),"Выйти из полного экрана");
            g_list_free(tops);check(button,"reachable pointer exit menu");
            capture(nullptr,"fullscreen-exit-menu.png");
            check(gtk_test_widget_click(button,1,GdkModifierType(0)),"native pointer exit event delivered");
            smoke_step_=7;return;
        }
        if(fullscreen_.actual)return;
        check(!state && !Config::load(config_path_).fullscreen && store_->load()->moves.empty() && !offline_->engine_active(),"view-only fullscreen preserves save and engine state");
        check(saved_bytes()==save_before_fullscreen,"all fullscreen/cursor actions leave identical save bytes");
        capture(window_,"fullscreen-exited.png");done();return;
    }
}
} // namespace machess
