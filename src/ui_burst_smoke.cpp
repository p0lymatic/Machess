#include "ui.hpp"
#include <cstring>
#include <iostream>
#include <stdexcept>
namespace machess {
namespace {
using Surface=std::unique_ptr<cairo_surface_t,decltype(&cairo_surface_destroy)>;
Surface surface(int w,int h) {return Surface(cairo_image_surface_create(CAIRO_FORMAT_ARGB32,w,h),cairo_surface_destroy);}
bool equal(cairo_surface_t* a,cairo_surface_t* b) {
    cairo_surface_flush(a);cairo_surface_flush(b);
    return std::memcmp(cairo_image_surface_get_data(a),cairo_image_surface_get_data(b),
        cairo_image_surface_get_stride(a)*cairo_image_surface_get_height(a))==0;
}
}
void App::burst_render_smoke() {
    auto check=[](bool ok,const char* message){if(!ok)throw std::runtime_error(message);};
    local_game();
    for(auto u:{"f2f3","e7e5","g2g4","d8h4"}) {smoke_click(std::string(u,2));smoke_click(std::string(u+2,2));}
    animation_.finish();sync_result();
    check(result_pending_ && !result_panel_ && mate_.effect=="burst","render fixture is actual newly confirmed legal mate");
    auto saved_bytes=[&] {
        auto path=config_path_.substr(0,config_path_.find_last_of('/'))+"/state/session.json";
        gchar* data=nullptr;gsize n=0;check(g_file_get_contents(path.c_str(),&data,&n,nullptr),"read completed autosave");
        std::string result(data,n);g_free(data);return result;
    };
    auto bytes=saved_bytes(),fen=board().fen();auto moves=offline_->record().moves;
    auto selected_set=config_.pieces;
    int cases=0;
    for(auto set:{"classic","geometric","minimal"}) for(char king:{'K','k'}) {
        config_.pieces=set;
        for(int size:{160,320,400,600}) for(int sq:{0,7,27,56,63}) for(bool flip:{false,true}) {
            constexpr int margin=24;
            double cell=size/8.,piece_size=cell*.88;
            double x=margin+(flip?7-sq%8:sq%8)*cell+cell*.06;
            double y=margin+(flip?sq/8:7-sq/8)*cell+cell*.06;
            mate_.start(sq,1000,320,"expressive","burst");
            auto render=[&](int64_t now) {
                auto out=surface(size+2*margin,size+2*margin);auto cr=cairo_create(out.get());
                draw_mate(cr,king,x,y,piece_size,margin,margin,size,now);
                check(cairo_status(cr)==CAIRO_STATUS_SUCCESS,"Cairo burst status");cairo_destroy(cr);
                cairo_surface_flush(out.get());return out;
            };
            auto a=render(1800),b=render(1800);
            check(equal(a.get(),b.get()),"same elapsed time gives identical native raster");
            auto data=cairo_image_surface_get_data(a.get());int stride=cairo_image_surface_get_stride(a.get());
            bool quadrants[4]={};int visible=0;
            for(int py=0;py<size+2*margin;py++)for(int px=0;px<size+2*margin;px++) {
                auto pixel=reinterpret_cast<uint32_t*>(data+py*stride)[px];
                bool inside=px>=margin && px<margin+size && py>=margin && py<margin+size;
                if(!inside)check(pixel==0,"burst raster strictly clipped to board");
                else if(pixel) {visible++;quadrants[(px-margin>size/2?1:0)+(py-margin>size/2?2:0)]=true;}
            }
            check(visible>20,"selected king has visible native fragments");
            for(bool seen:quadrants)check(seen,"actual cached fragments reach every board quadrant");
            auto end=render(2280);auto blank=surface(size+2*margin,size+2*margin);
            check(equal(end.get(),blank.get()),"native fade endpoint is exactly transparent");
            ++cases;
        }
        // Stress the clip at the top-left boundary before departure, with half a king outside.
        mate_.start(0,1000,320,"expressive","burst");
        auto edge=surface(448,448);auto cr=cairo_create(edge.get());
        draw_mate(cr,king,2,2,44,24,24,400,1000);cairo_destroy(cr);cairo_surface_flush(edge.get());
        auto data=cairo_image_surface_get_data(edge.get());int stride=cairo_image_surface_get_stride(edge.get());
        for(int y=0;y<448;y++)for(int x=0;x<448;x++)if(x<24 || y<24 || x>=424 || y>=424)
            check(reinterpret_cast<uint32_t*>(data+y*stride)[x]==0,"clip survives translate/scale even at the boundary");
    }
    config_.pieces=selected_set;
    auto render_board=[&] {
        auto out=surface(448,448);auto cr=cairo_create(out.get());
        draw_board(cr,board(),24,24,400,false,animation_,-1,{});cairo_destroy(cr);cairo_surface_flush(out.get());return out;
    };
    mate_.cancel();auto whole=render_board();
    mate_.start(square("e1"),monotonic_ms()-2000,320,"expressive","burst");auto held=render_board();
    auto before=cairo_image_surface_get_data(whole.get()),after=cairo_image_surface_get_data(held.get());
    int stride=cairo_image_surface_get_stride(whole.get()),king_pixels=0;
    for(int y=0;y<448;y++)for(int x=0;x<448;x++) {
        bool same=reinterpret_cast<uint32_t*>(before+y*stride)[x]==reinterpret_cast<uint32_t*>(after+y*stride)[x];
        if(x<224 || x>=274 || y<374 || y>=424)check(same,"all stationary pieces stay pixel-identical outside losing king square");
        else if(!same)++king_pixels;
    }
    check(king_pixels>100,"finished overlay hides only the visual king");
    cancel_mate();auto restored=render_board();check(equal(whole.get(),restored.get()),"cancel restores whole native board exactly");
    check(board().fen()==fen && offline_->record().moves==moves && saved_bytes()==bytes,"overlay never changes FEN history or completed autosave bytes");
    sync_result();check(!result_panel_,"render cancellation suppresses stale deferred modal");
    update();capture(window_,"burst-geometry-board.png");
    std::cout<<"native burst raster OK cases="<<cases<<" sets=3 colors=2 sizes=160/320/400/600 origins=corner/edge/center flip=both clip/determinism/fade/stationary/save-bytes\n";
}
} // namespace machess
