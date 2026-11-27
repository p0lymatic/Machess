#include "offline.hpp"
#include <iostream>
#include <stdexcept>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do {if(!(x))throw std::runtime_error(#x);}while(0)
int main(int argc,char**argv) {
 try {
    CHECK(argc==5);std::string action=argv[1],scenario=argv[2],path=argv[3],exe=argv[4];
    SessionStore store(path);Offline game(store);
    auto wait_for=[&](std::function<bool()> ready) {
        auto deadline=monotonic_ms()+4000;
        while(!ready() && game.error.empty() && monotonic_ms()<deadline){game.tick();usleep(2000);}
        CHECK(game.error.empty() && ready());
    };
    if(action=="worker") {
        Session s;s.flipped=true;s.engine.executable=exe;
        if(scenario!="local") s.mode="bot";
        if(scenario=="bot-reply") s.human_white=false;
        if(scenario=="completed") s.terminal="resigned";
        CHECK(game.replace(s));
        if(scenario=="local" || scenario=="human-thinking") CHECK(game.human_move("e2e4"));
        if(scenario=="human-thinking") wait_for([&]{return game.engine_searching();});
        if(scenario=="bot-reply") wait_for([&]{return game.record().moves.size()==1;});
        std::cout<<"SAVED"<<std::endl;
        for(;;) pause(); // parent SIGKILL: no destructor, GTK close handler or exit save
    }
    CHECK(game.record().flipped);
    if(scenario=="completed") {CHECK(game.record().terminal=="resigned");game.tick();CHECK(!game.engine_active());}
    else {
        CHECK(game.record().moves==std::vector<std::string>{"e2e4"});
        CHECK(game.board().at(square("e4"))=='P');
        if(scenario=="human-thinking") {
            CHECK(game.record().human_white);wait_for([&]{return game.record().moves.size()==2;});
            CHECK(game.record().moves[1]=="e7e5");
            for(int i=0;i<100;i++){game.tick();usleep(1000);}CHECK(game.record().moves.size()==2);
        } else if(scenario=="bot-reply") CHECK(!game.record().human_white && game.can_human());
        else CHECK(game.record().mode=="local");
    }
    std::cout<<"crash restore "<<scenario<<" OK"<<std::endl;
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
