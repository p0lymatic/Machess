#include "ui.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <iomanip>
#include <sstream>
#include <stdexcept>
namespace machess {
namespace {
void ink(cairo_t* cr,const std::string& s) {
    auto v=std::stoul(s.substr(1),nullptr,16);
    cairo_set_source_rgb(cr,((v>>16)&255)/255.,((v>>8)&255)/255.,(v&255)/255.);
}
void paragraph(cairo_t* cr,const std::string& s,double x,double y,double width,double height,int size,const std::string& c) {
    auto layout=pango_cairo_create_layout(cr);auto font=pango_font_description_from_string(("Sans "+std::to_string(size)).c_str());
    pango_layout_set_font_description(layout,font);pango_layout_set_text(layout,s.c_str(),-1);
    pango_layout_set_width(layout,width*PANGO_SCALE);pango_layout_set_wrap(layout,PANGO_WRAP_WORD_CHAR);
    pango_layout_set_height(layout,height*PANGO_SCALE);pango_layout_set_ellipsize(layout,PANGO_ELLIPSIZE_END);
    ink(cr,c);cairo_move_to(cr,x,y);pango_cairo_show_layout(cr,layout);
    pango_font_description_free(font);g_object_unref(layout);
}
void pack(GtkWidget* box,GtkWidget* child,bool expand=false) {gtk_box_pack_start(GTK_BOX(box),child,expand,expand,0);}

}
void App::draw_badge(cairo_t* cr,Quality q,double x,double y,double size) {
    cairo_save(cr);cairo_translate(cr,x,y);cairo_scale(cr,size/20,size/20);
    auto c=q==Quality::Blunder?"#d97575":q==Quality::Mistake?"#e0a269":q==Quality::Inaccuracy?"#d7c773":q==Quality::Mate?"#b9cbdc":"#a7c881";
    ink(cr,c);cairo_arc(cr,10,10,9.5,0,6.284);cairo_fill(cr);
    ink(cr,"#1c2420");cairo_set_line_width(cr,1.7);cairo_set_line_cap(cr,CAIRO_LINE_CAP_ROUND);cairo_set_line_join(cr,CAIRO_LINE_JOIN_ROUND);
    if(q==Quality::Mate) {
        for(double u:{7.,12.}) {cairo_move_to(cr,u+1,4);cairo_line_to(cr,u-1,16);}
        for(double v:{8.,12.}) {cairo_move_to(cr,4,v);cairo_line_to(cr,16,v);}cairo_stroke(cr);
    } else if(q==Quality::Draw) {
        cairo_move_to(cr,5,8);cairo_line_to(cr,15,8);cairo_move_to(cr,5,12);cairo_line_to(cr,15,12);cairo_stroke(cr);
    } else if(q==Quality::Best) {
        for(int i=0;i<10;i++){double a=-1.570796+i*3.141593/5,r=i%2?3:6.5;double px=10+r*std::cos(a),py=10+r*std::sin(a);if(i)cairo_line_to(cr,px,py);else cairo_move_to(cr,px,py);}cairo_close_path(cr);cairo_fill(cr);
    } else if(q==Quality::Good) {
        cairo_move_to(cr,5,10);cairo_line_to(cr,9,14);cairo_line_to(cr,15,6);cairo_stroke(cr);
    } else if(q==Quality::Forced) {
        cairo_move_to(cr,4,10);cairo_line_to(cr,16,10);cairo_move_to(cr,12,6);cairo_line_to(cr,16,10);cairo_line_to(cr,12,14);cairo_stroke(cr);
    } else {
        auto question=[&](double dx) {
            cairo_move_to(cr,dx+1,6);cairo_curve_to(cr,dx+1,2,dx+7,3,dx+7,6);
            cairo_curve_to(cr,dx+7,8,dx+4,8,dx+4,11);cairo_stroke(cr);
            cairo_arc(cr,dx+4,14,1,0,6.284);cairo_fill(cr);
        };
        if(q==Quality::Blunder){cairo_save(cr);cairo_translate(cr,2,1);cairo_scale(cr,.75,.9);question(0);question(10);cairo_restore(cr);}
        else {question(3);if(q==Quality::Inaccuracy){cairo_move_to(cr,14,5);cairo_line_to(cr,14,10);cairo_stroke(cr);cairo_arc(cr,14,14,1,0,6.284);cairo_fill(cr);}}
    }
    cairo_restore(cr);
}
std::optional<Result> App::current_result() const {
    if(online_ && client_.game.loaded) return result(client_.game,client_.participant()?std::optional<bool>(client_.own_white()):std::optional<bool>{});
    return result(offline_->record(),offline_->board());
}
std::string App::result_signature() const {
    auto r=current_result();if(!r) return {};
    return (online_?offline_->record().online_id:offline_->record().start_fen)+"/"+
        (online_ && client_.game.loaded?client_.game.board.fen():offline_->board().fen())+"/"+r->score+"/"+r->reason;
}
void App::sync_result() {
    if(online_ && client_.game.loaded && result(client_.game)) {
        const auto& g=client_.game;const auto& saved=offline_->record();
        if(saved.mode=="online" && g.id==saved.online_id &&
           (saved.moves!=g.moves || saved.server_status!=g.status || saved.server_winner!=g.winner)) {
            Session s=saved;s.start_fen=g.initial_fen=="startpos"?Board().fen():g.initial_fen;
            s.moves=g.moves;s.terminal="finished";s.server_status=g.status;s.server_winner=g.winner;
            s.human_white=client_.participant()?client_.own_white():!flipped_;
            if(!offline_->complete_online(s)) message_=offline_->error;
        }
    }
    review_.set_live_online(online_ && !current_result());
    auto signature=result_signature();
    if(signature.empty() && !reviewing_ && (!online_ || client_.game.live())) mate_armed_=true;
    if(result_pending_) {
        auto now=monotonic_ms();
        gtk_widget_queue_draw(canvas_);
        // Keep the faded image hidden until result dismissal, without changing the board.
        if(!mate_.active(now)) {result_pending_=false;show_result();update();}
    }
    if(!signature.empty() && result_seen_.empty()) {
        result_seen_=signature;
        if(!reviewing_) {
            auto r=current_result();
            if(mate_armed_ && (online_ || mate_move_) && r && r->mate && board().outcome()=="Мат" && config_.motion!="off") {
                int king=-1;
                for(int s=0;s<64;s++) if(board().at(s)==(board().white()?'K':'k')) king=s;
                // Last move lands before the king begins its independent visual effect.
                auto start=animation_.active(monotonic_ms())?animation_.start_ms+animation_.duration:monotonic_ms();
                mate_.start(king,start,config_.duration,config_.motion,config_.mate_effect);result_pending_=true;
            } else {animation_.finish();show_result();}
            mate_armed_=false;mate_move_=false;update();
        }
    }
}
void App::show_result() {
    if(result_pending_) return;
    auto r=current_result();if(!r) return;
    if(result_panel_) {gtk_window_present(GTK_WINDOW(result_panel_));return;}
    auto d=gtk_dialog_new_with_buttons("Результат",GTK_WINDOW(window_),GTK_DIALOG_DESTROY_WITH_PARENT,
        "Разбор",1,"Новая партия",2,"К доске",GTK_RESPONSE_CLOSE,nullptr);
    result_panel_=d;gtk_window_set_position(GTK_WINDOW(d),GTK_WIN_POS_CENTER_ON_PARENT);
    gtk_window_set_default_size(GTK_WINDOW(d),400,-1);
    auto area=gtk_drawing_area_new();gtk_widget_set_size_request(area,380,178);pack(GTK_DIALOG(d)->vbox,area,true);
    struct View {App* app;Result result;};auto view=new View{this,*r};
    g_signal_connect_data(area,"expose-event",G_CALLBACK(+[](GtkWidget* w,GdkEventExpose*,gpointer data)->gboolean {
        auto v=static_cast<View*>(data);auto a=v->app;auto cr=gdk_cairo_create(w->window);
        ink(cr,"#202220");cairo_paint(cr);
        a->draw_badge(cr,v->result.mate?Quality::Mate:v->result.winner_white?Quality::Best:Quality::Draw,22,22,38);
        a->text(cr,v->result.title,76,24,29,"#eeeeee",w->allocation.width-88,true);
        a->text(cr,v->result.score,24,76,38,a->config_.accent,w->allocation.width-48,true);
        a->text(cr,v->result.reason,24,132,20,"#cccccc",w->allocation.width-48);
        cairo_destroy(cr);return TRUE;
    }),view,+[](gpointer p,GClosure*){delete static_cast<View*>(p);},GConnectFlags(0));
    g_signal_connect(d,"destroy",G_CALLBACK(+[](GtkWidget*,gpointer p){
        auto a=static_cast<App*>(p);a->result_panel_=nullptr;a->cancel_mate();
    }),this);
    g_signal_connect(d,"response",G_CALLBACK(+[](GtkDialog* dialog,int response,gpointer p){
        auto a=static_cast<App*>(p);gtk_widget_destroy(GTK_WIDGET(dialog));
        if(response==1) a->show_review();
        else if(response==2) {if(a->offline_->record().mode=="bot")a->bot_dialog();else a->local_game();}
        else a->update();
    }),this);
    present_panel(d);
}
void App::install_review_header(GtkWidget* root) {
    review_header_=gtk_hbox_new(FALSE,5);gtk_container_set_border_width(GTK_CONTAINER(review_header_),4);
    auto add=[&](const char* name,std::function<void()> f){auto w=action(name,f);gtk_widget_set_size_request(w,-1,34);pack(review_header_,w,true);};
    add("Начало",[this]{select_review(0);});add("Назад",[this]{select_review(review_ply_-1);});
    add("Вперёд",[this]{select_review(review_ply_+1);});add("Конец",[this]{select_review(review_.game().moves.size());});
    add("Сводка",[this]{
        auto d=gtk_dialog_new_with_buttons("Сводка разбора",GTK_WINDOW(window_),GTK_DIALOG_DESTROY_WITH_PARENT,
            "Закрыть",GTK_RESPONSE_CLOSE,nullptr);
        std::string body;
        for(bool white:{true,false}) {
            auto s=review_.summary(white);
            body+=(white?"Белые":"Чёрные")+std::string(" · ")+std::to_string(s.evaluated)+"/"+std::to_string(s.total)+"\n";
            for(int i=0;i<8;i++) if(s.categories[i]) body+=std::string(quality_name(Quality(i)))+": "+std::to_string(s.categories[i])+"\n";
            body+="\n";
        }
        auto label=gtk_label_new(body.c_str());gtk_misc_set_alignment(GTK_MISC(label),0,0);
        gtk_misc_set_padding(GTK_MISC(label),18,12);pack(GTK_DIALOG(d)->vbox,label);
        g_signal_connect(d,"response",G_CALLBACK(+[](GtkDialog* d,int,gpointer){gtk_widget_destroy(GTK_WIDGET(d));}),nullptr);
        present_panel(d);
    });
    add("Повторить",[this]{review_.open(review_.game());update();});
    add("К доске",[this]{leave_review();});pack(root,review_header_);
    gtk_widget_show_all(review_header_);gtk_widget_hide(review_header_);gtk_widget_set_no_show_all(review_header_,TRUE);
}
void App::show_review() {
    if(!current_result() || (online_ && client_.game.live())) return;
    Session s=offline_->record();
    if(online_ && client_.game.loaded) {
        s.mode="online";s.start_fen=client_.game.initial_fen=="startpos"?Board().fen():client_.game.initial_fen;
        s.moves=client_.game.moves;s.terminal="finished";s.server_status=client_.game.status;s.server_winner=client_.game.winner;
    }
    cancel_mate();keyboard_.reset();key_feedback_.clear();
    review_.set_live_online(false);offline_->pause();
    if(!review_.open(s)) {report(review_.error);return;}
    if(result_panel_) gtk_widget_destroy(result_panel_);
    animation_.finish();selected_=-1;reviewing_=true;review_scroll_=0;
    s.replay(&review_sans_);
    if(normal_header_) gtk_widget_hide(normal_header_);
    gtk_widget_show(review_header_);select_review(s.moves.size());
    gtk_widget_grab_focus(canvas_);
}
void App::leave_review() {
    review_.cancel();if(reviewing_) flipped_=offline_->record().flipped;reviewing_=false;
    if(result_panel_) gtk_widget_destroy(result_panel_);
    if(review_header_) gtk_widget_hide(review_header_);
    if(normal_header_) gtk_widget_show(normal_header_);
    if(canvas_) update();
}
void App::select_review(int ply) {
    review_ply_=std::clamp(ply,0,int(review_.game().moves.size()));
    review_board_=Board::from_fen(review_.game().start_fen);
    for(int i=0;i<review_ply_;i++) review_board_.play_uci(review_.game().moves[i]);
    int rows=std::max(1,int((cell_*8-50)/29));
    if(review_ply_>0 && review_ply_-1<review_scroll_)review_scroll_=review_ply_-1;
    if(review_ply_-1>=review_scroll_+rows)review_scroll_=review_ply_-rows;
    update();
}
void App::draw_review(cairo_t* cr,int w,int) {
    double size=cell_*8,right=bx_+size+28,side=bx_-40,rw=w-right-16,top=by_+4;
    std::optional<Move> last;
    if(review_ply_>0) {auto u=review_.game().moves[review_ply_-1];last=Move{square(u.substr(0,2)),square(u.substr(2,2)),u.size()==5?u[4]:char(0)};}
    Animation still;draw_board(cr,review_board_,bx_,by_,size,flipped_,still,-1,last);
    // Reserve a separate strip before the rank labels; never shrink the board.
    side=bx_-64;
    auto& evals=review_.evaluations();auto e=evals[review_ply_];
    auto fraction=bar_white_fraction(e?std::optional<Score>(e->score):std::nullopt);
    double barx=bx_-35,barw=10,white=fraction.value_or(.5)*size;
    ink(cr,"#111111");cairo_rectangle(cr,barx,by_,barw,size);cairo_fill(cr);
    ink(cr,"#f3f1e9");cairo_rectangle(cr,barx,bar_white_at_top(flipped_)?by_:by_+size-white,barw,white);cairo_fill(cr);
    if(!fraction) {
        // Pending is visibly distinct from a measured equality.
        ink(cr,"#777777");cairo_rectangle(cr,barx,by_,barw,size);cairo_fill(cr);
        text(cr,"?",barx+1,by_+size/2-10,11,"#eeeeee",barw);
    }
    ink(cr,"#777777");cairo_set_line_width(cr,1);
    cairo_rectangle(cr,barx-.5,by_-.5,barw+1,size+1);cairo_stroke(cr);
    if(last) if(auto q=review_.quality(review_ply_-1)) {
        if(auto badge=review_badge(last->to,flipped_,bx_,by_,cell_,q))
            draw_badge(cr,*q,badge->x,badge->y,badge->size);
    }
    text(cr,"РАЗБОР",16,top,12,"#aaaaaa",side);
    text(cr,std::to_string(review_ply_)+" / "+std::to_string(review_.game().moves.size()),16,top+22,21,"#eeeeee",side);
    text(cr,"Оценка белых",16,top+58,side<120?11:13,"#aaaaaa",side);
    text(cr,e?score_text(e->score):"…",16,top+78,28,config_.accent,side,true);
    if(review_ply_>0) if(auto q=review_.quality(review_ply_-1)) {
        draw_badge(cr,*q,16,top+121,18);text(cr,quality_name(*q),40,top+120,14,"#eeeeee",side-24);
    }
    text(cr,"Точность",16,top+158,15,"#aaaaaa",side);
    for(int i=0;i<2;i++) {
        auto s=review_.summary(i==0);auto a=s.accuracy();
        std::ostringstream value;value<<(i==0?"Белые  ":"Чёрные  ");
        if(a) value<<std::fixed<<std::setprecision(1)<<*a<<"%";else value<<"—";
        text(cr,value.str(),16,top+184+i*44,side<120?11:15,"#eeeeee",side);
        text(cr,std::to_string(s.evaluated)+"/"+std::to_string(s.total)+
            (s.evaluated<s.total?" · частично":s.forced && side>=120?" · вын. "+std::to_string(s.forced):""),
            16,top+205+i*44,side<120?9:11,"#aaaaaa",side);
    }
    auto progress=!review_.error.empty()?review_.error:review_.complete()?"Разбор завершён":
        "Позиции: "+std::to_string(review_.evaluated())+" / "+std::to_string(evals.size());
    paragraph(cr,progress,16,by_+size-39,side,38,10,!review_.error.empty()?"#d97575":"#aaaaaa");
    text(cr,"ХОДЫ",right,top,13,"#aaaaaa",rw);
    auto& sans=review_sans_;
    text(cr,"Stockfish",right,top+19,14,"#aaaaaa",rw);
    int rows=std::max(1,int((size-50)/29));review_scroll_=std::clamp(review_scroll_,0,std::max(0,int(sans.size())-rows));
    auto start=Board::from_fen(review_.game().start_fen);
    std::istringstream fen(start.fen());std::string token;int full=1;for(int i=0;i<5;i++)fen>>token;fen>>full;
    for(int row=0;row<rows && review_scroll_+row<int(sans.size());row++) {
        int i=review_scroll_+row;double y=by_+42+row*29;
        if(i+1==review_ply_) {ink(cr,"#343c30");cairo_rectangle(cr,right-4,y-2,rw+8,28);cairo_fill(cr);}
        if(auto q=review_.quality(i)) draw_badge(cr,*q,right,y+3,17);
        int offset=i+(start.white()?0:1);std::string n=std::to_string(full+offset/2)+(offset%2?"… ":". ");
        text(cr,n+sans[i],right+22,y+1,16,"#eeeeee",std::max(35.,rw-76));
        if(evals[i+1]) text(cr,score_text(evals[i+1]->score),right+rw-52,y+3,14,config_.accent,52);
    }
}
} // namespace machess
