#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace machess {
namespace {cairo_user_data_key_t shard_bounds_key;}
void App::cache_shards() {
    for(const auto& kv:assets_) {
        if(kv.first.back()!='k')continue;
        auto& layers=shards_[kv.first];
        for(int i=0;i<9;i++) layers.push_back(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,90,90));
        cairo_surface_flush(kv.second);
        auto data=cairo_image_surface_get_data(kv.second);int stride=cairo_image_surface_get_stride(kv.second);
        for(int y=0;y<90;y++)for(int x=0;x<90;x++) {
            int i=porcelain_shard((x+.5)*144/90,(y+.5)*144/90);
            auto dest=cairo_image_surface_get_data(layers[i])+y*cairo_image_surface_get_stride(layers[i]);
            reinterpret_cast<uint32_t*>(dest)[x]=reinterpret_cast<uint32_t*>(data+y*stride)[x];
        }
        for(auto layer:layers) {
            cairo_surface_mark_dirty(layer);
            auto pixels=cairo_image_surface_get_data(layer);int step=cairo_image_surface_get_stride(layer);
            int xmin=90,xmax=0,ymin=90,ymax=0;
            for(int y=0;y<90;y++)for(int x=0;x<90;x++) if(reinterpret_cast<uint32_t*>(pixels+y*step)[x]) {
                xmin=std::min(xmin,x);xmax=std::max(xmax,x+1);ymin=std::min(ymin,y);ymax=std::max(ymax,y+1);
            }
            auto center=new double[2]{(xmin+xmax)*.5*144/90,(ymin+ymax)*.5*144/90};
            cairo_surface_set_user_data(layer,&shard_bounds_key,center,+[](void* p){delete[] static_cast<double*>(p);});
        }
    }
}
void App::draw_mate(cairo_t* cr,char p,double x,double y,double size) {
    auto key=config_.pieces+"-"+(std::isupper(p)?"w":"b")+"k";
    auto it=shards_.find(key);if(it==shards_.end())return;
    cairo_save(cr);cairo_translate(cr,x,y);cairo_scale(cr,size/144,size/144);
    for(int i=0;i<9;i++) {
        // Rotation around each fragment's cached alpha bounds, as in the motion study.
        auto layer=it->second[i];
        auto bounds=static_cast<double*>(cairo_surface_get_user_data(layer,&shard_bounds_key));
        double cx=bounds[0],cy=bounds[1];
        auto pose=mate_.sample(i,monotonic_ms(),cx);
        cairo_save(cr);cairo_translate(cr,pose.dx,pose.dy);
        cairo_translate(cr,cx,cy);cairo_rotate(cr,pose.angle);cairo_translate(cr,-cx,-cy);
        cairo_scale(cr,144./90,144./90);
        cairo_set_source_rgba(cr,0,0,0,.22*pose.alpha);
        cairo_mask_surface(cr,layer,3*90./144,5*90./144);
        cairo_set_source_surface(cr,layer,0,0);cairo_paint_with_alpha(cr,pose.alpha);
        cairo_restore(cr);
    }
    cairo_restore(cr);
}
void App::cancel_mate() {mate_.cancel();mate_move_=false;result_pending_=false;}

void App::motion_smoke_tick() {
    auto check=[](bool ok,const char* what){if(!ok)throw std::runtime_error(what);};
    if(offline_smoke_=="motion-online") {
        if(smoke_step_==0) {
            // Server-shaped stream fixtures through the real reconciler; no account/network.
            online_=true;mate_armed_=false;result_seen_.clear();
            client_.game.reconcile(R"({"type":"gameFull","id":"abc12345","variant":{"key":"standard"},"state":{"moves":"f2f3 e7e5 g2g4 d8h4","status":"mate","winner":"black"}})",monotonic_ms());
            client_.on_change();sync_result();
            check(!mate_.enabled && result_panel_,"opening completed online game does not animate");
            gtk_widget_destroy(result_panel_);client_.game=Game();result_seen_.clear();
            client_.game.reconcile(R"({"type":"gameFull","id":"abc12345","variant":{"key":"standard"},"state":{"moves":"f2f3 e7e5 g2g4 d8h4","status":"started"}})",monotonic_ms());
            client_.on_change();sync_result();
            check(!current_result() && !mate_.enabled && !review_.active(),"unconfirmed online mate cannot animate or analyze");
            client_.game.reconcile(R"({"type":"gameState","moves":"f2f3 e7e5 g2g4 d8h4","status":"mate","winner":"black"})",monotonic_ms());
            client_.on_change();sync_result();
            check(result_pending_ && mate_.enabled && !result_panel_,"new server confirmation animates once");
            auto start=mate_.start_ms;client_.on_change();sync_result();
            check(mate_.start_ms==start,"duplicate confirmation never restarts effect");
            cancel_mate();sync_result();check(!result_panel_,"cancel suppresses deferred result");
            std::cout<<"native motion online reconciliation gates OK (offline fixtures)\n";
            gtk_widget_destroy(window_);return;
        }
    }
    if(offline_smoke_=="motion-restore") {
        check(current_result() && current_result()->mate && !mate_.enabled && !result_pending_ && !result_panel_,"restore must not animate or reopen result");
        capture(window_,"restored-king.png");std::cout<<"native motion restore OK\n";gtk_widget_destroy(window_);return;
    }
    if(smoke_step_==0) {
        config_.motion=offline_smoke_=="motion-off"?"off":offline_smoke_=="motion-soft"?"soft":"expressive";
        local_game();
        // Cached layers must reconstruct every source pixel exactly, for all sets and colors.
        for(auto& kv:shards_) {
            auto src=assets_.at(kv.first);cairo_surface_flush(src);
            auto data=cairo_image_surface_get_data(src);int stride=cairo_image_surface_get_stride(src);
            for(int y=0;y<90;y++) for(int x=0;x<90;x++) {
                uint32_t sum=0;int occupied=0;
                for(auto shard:kv.second) {auto p=reinterpret_cast<uint32_t*>(cairo_image_surface_get_data(shard)+y*cairo_image_surface_get_stride(shard))[x];if(p){sum=p;occupied++;}}
                auto expected=reinterpret_cast<uint32_t*>(data+y*stride)[x];
                check(sum==expected && occupied==(expected?1:0),"exact cached king partition");
            }
        }
        smoke_click("f2");smoke_click("f3");smoke_click("e7");smoke_click("e5");
        check(!mate_.enabled && !current_result(),"ordinary moves never shatter");
        smoke_click("g2");smoke_click("g4");smoke_click("d8");smoke_click("h4");
        check(offline_->record().moves.size()==4 && board().outcome()=="Мат","actual native mate input");
        smoke_step_=1;smoke_wait_=0;return;
    }
    if(smoke_step_==1 && offline_smoke_!="motion-off") {
        check(result_pending_ && !result_panel_,"result must wait for animation");
        check(mate_.enabled && mate_.square==square("e1"),"newly confirmed mate starts effect");
        smoke_step_=2;
    }
    if(offline_smoke_=="motion-cancel" && smoke_step_==2) {
        flip_board();check(!mate_.enabled && !result_pending_,"flip cancels mate and delayed dialog");
        mate_.start(square("e1"),monotonic_ms(),config_.duration,config_.motion);result_pending_=true;
        show_review();check(reviewing_ && !mate_.enabled,"review never replays effect");select_review(0);select_review(4);leave_review();
        check(!mate_.enabled && store_->load()->moves.size()==4,"review leaves mate save intact");
        // Independently exercise a new-game interruption while the effect is running.
        mate_.start(square("e1"),monotonic_ms(),config_.duration,config_.motion);result_pending_=true;
        local_game();check(!mate_.enabled && !current_result() && !result_pending_,"new game cancels effect");
        Session draw;draw.start_fen="7k/5Q2/6K1/8/8/8/8/8 b - - 0 1";
        check(offline_->replace(draw),"stalemate fixture");offline_changed();smoke_step_=3;return;
    }
    if(offline_smoke_=="motion-cancel" && smoke_step_==3) {
        check(!mate_.enabled && result_panel_ && !current_result()->mate,"draw has no effect");
        std::cout<<"native motion cancellation/review/draw OK\n";gtk_widget_destroy(window_);return;
    }
    if(!result_panel_) {
        if(++smoke_wait_%2==0) {
            std::ostringstream name;name<<"frame-"<<std::setw(3)<<std::setfill('0')<<smoke_wait_/2<<".png";
            capture(window_,name.str());
        }
        return;
    }
    check(!result_pending_ && !mate_.active(monotonic_ms()),"effect completes before result");
    if(offline_smoke_!="motion-off")check(mate_.enabled,"faded king must not flash back before result is dismissed");
    check(board().at(square("e1"))=='K' && store_->load()->moves==offline_->record().moves,"king and durable game remain logical");
    capture(nullptr,"mate-held.png");capture(result_panel_,"mate-result.png");gtk_widget_destroy(result_panel_);
    check(!mate_.enabled,"closing result restores static king");update();capture(window_,"mate-board.png");
    std::cout<<"native motion "<<offline_smoke_<<" OK cached partitions=6x9 saved plies=4 frames="<<smoke_wait_/2<<"\n";
    gtk_widget_destroy(window_);
}
} // namespace machess
