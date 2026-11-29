#include "ui.hpp"
#include "version.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
namespace machess {
void App::show_updates() {
    if(updates_){gtk_window_present(GTK_WINDOW(updates_));return;}
    updates_=gtk_dialog_new_with_buttons("Обновления",GTK_WINDOW(window_),
        GtkDialogFlags(GTK_DIALOG_MODAL|GTK_DIALOG_DESTROY_WITH_PARENT),"Закрыть",GTK_RESPONSE_CLOSE,nullptr);
    gtk_window_set_default_size(GTK_WINDOW(updates_),440,-1);
    auto box=GTK_DIALOG(updates_)->vbox;
    gtk_container_set_border_width(GTK_CONTAINER(box),12);
    gtk_box_set_spacing(GTK_BOX(box),10);
    auto version=gtk_label_new((std::string("Machess ")+MACHESS_VERSION+" · "+MACHESS_PLATFORM+" / "+MACHESS_ARCH).c_str());
    gtk_box_pack_start(GTK_BOX(box),version,FALSE,FALSE,0);
    if(smoke_) gtk_box_pack_start(GTK_BOX(box),gtk_label_new("Локальная HTTP-проверка"),FALSE,FALSE,0);
    updates_status_=gtk_label_new("");
    gtk_label_set_line_wrap(GTK_LABEL(updates_status_),TRUE);
    gtk_label_set_selectable(GTK_LABEL(updates_status_),TRUE);
    gtk_widget_set_size_request(updates_status_,400,-1);
    gtk_box_pack_start(GTK_BOX(box),updates_status_,FALSE,FALSE,0);
    updates_progress_=gtk_progress_bar_new();
    gtk_box_pack_start(GTK_BOX(box),updates_progress_,FALSE,FALSE,0);
    auto automatic=gtk_check_button_new_with_label("Проверять при запуске");
    gtk_toggle_button_set_active(GTK_TOGGLE_BUTTON(automatic),updater_&&updater_->automatic());
    gtk_widget_set_sensitive(automatic,bool(updater_));
    g_signal_connect(automatic,"toggled",G_CALLBACK(+[](GtkToggleButton* b,gpointer p){
        auto a=static_cast<App*>(p);
        try{if(a->updater_)a->updater_->set_automatic(gtk_toggle_button_get_active(b));}
        catch(const std::exception& e){a->report(e.what());}
    }),this);
    gtk_box_pack_start(GTK_BOX(box),automatic,FALSE,FALSE,0);
    auto actions=gtk_hbox_new(FALSE,8);gtk_box_pack_start(GTK_BOX(box),actions,FALSE,FALSE,0);
    auto add=[&](const char* label,std::function<void()> f){auto b=action(label,std::move(f));gtk_box_pack_start(GTK_BOX(actions),b,TRUE,TRUE,0);return b;};
    updates_check_=add("Проверить",[this]{if(updater_)updater_->check();updates_tick();});
    updates_download_=add("Скачать",[this]{if(updater_)updater_->download();updates_tick();});
    updates_install_=add("Установить",[this]{
        if(!updater_||(online_&&client_.game.live()))return;
        if(smoke_)updater_->install([](const std::string&){return false;});
        else updater_->install();
        updates_tick();
    });
    updates_cancel_=add("Отмена",[this]{if(updater_)updater_->cancel();updates_tick();});
    g_signal_connect(updates_,"response",G_CALLBACK(+[](GtkDialog* d,gint,gpointer){gtk_widget_destroy(GTK_WIDGET(d));}),nullptr);
    g_signal_connect(updates_,"destroy",G_CALLBACK(+[](GtkWidget*,gpointer p){auto a=static_cast<App*>(p);if(a->updater_&&a->updater_->busy())a->updater_->cancel();a->updates_=nullptr;}),this);
    present_panel(updates_);updates_tick();
}
void App::updates_tick() {
    if(updater_)updater_->tick();
    if(!updates_)return;
    auto state=updater_?updater_->state():UpdateState::Error;
    std::string status=updater_?updater_->message():updater_error_;
    bool live=online_&&client_.game.live();
    if(state==UpdateState::Ready&&live)status="Установка после партии";
    gtk_label_set_text(GTK_LABEL(updates_status_),status.c_str());
    gtk_widget_set_sensitive(updates_check_,updater_&&!updater_->busy());
    gtk_widget_set_sensitive(updates_download_,state==UpdateState::Available);
    gtk_widget_set_sensitive(updates_install_,state==UpdateState::Ready&&!live);
    gtk_widget_set_sensitive(updates_cancel_,updater_&&updater_->busy());
    if(state==UpdateState::Downloading){gtk_widget_show(updates_progress_);gtk_progress_bar_set_fraction(GTK_PROGRESS_BAR(updates_progress_),updater_->progress());}
    else gtk_widget_hide(updates_progress_);
}
void App::updates_smoke_tick() {
    auto check=[](bool b,const char* why){if(!b)throw std::runtime_error(why);};
    static std::string save;
    auto bytes=[&]{std::ifstream f(updates_smoke_session_);return std::string(std::istreambuf_iterator<char>(f),{});};
    if(++smoke_wait_<15)return;
    smoke_wait_=0;
    check(bool(updater_),updater_error_.c_str());
    if(smoke_step_==0){
        // A real legal move goes through the normal durable product path first.
        smoke_click("e2");smoke_click("e4");save=bytes();check(!save.empty(),"durable game fixture");
        show_updates();gtk_button_clicked(GTK_BUTTON(updates_check_));smoke_step_=1;
    }else if(smoke_step_==1&&!updater_->busy()){
        if(offline_smoke_=="updates-none"){
            check(updater_->state()==UpdateState::NoRelease,"native no release state");
            capture(nullptr,"updates-no-release-fixture.png");smoke_step_=4;
        }else{
            check(updater_->state()==UpdateState::Available,"native available fixture");
            capture(nullptr,"updates-available-fixture.png");
            gtk_button_clicked(GTK_BUTTON(updates_download_));smoke_step_=2;
        }
    }else if(smoke_step_==2&&!updater_->busy()){
        check(updater_->state()==UpdateState::Ready,"native verified package fixture");
        capture(nullptr,"updates-verified-fixture.png");
        gtk_button_clicked(GTK_BUTTON(updates_install_));smoke_step_=3;
    }else if(smoke_step_==3){
        check(updater_->state()==UpdateState::Error&&!updater_->package_path().empty(),"native no handler keeps verified package");
        capture(nullptr,"updates-no-handler-fixture.png");
        gtk_button_clicked(GTK_BUTTON(updates_check_));updater_->cancel();smoke_step_=4;
    }else if(smoke_step_==4&&!updater_->busy()){
        check(bytes()==save,"updates preserve byte-identical durable game");
        gtk_widget_destroy(updates_);
        gtk_widget_queue_draw(window_);gtk_widget_queue_draw(canvas_);
        smoke_step_=5;
    }else if(smoke_step_==5){
        check(!modal_open()&&bytes()==save,"closed updates return to unchanged game");
        capture(window_,"updates-return-game.png");
        std::cout<<"native "<<offline_smoke_<<" fixture OK; game bytes unchanged; no real installer invoked\n";
        gtk_main_quit();
    }
}
}
