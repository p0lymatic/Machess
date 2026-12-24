#include "engine.hpp"
#include <glib.h>
#include <iostream>
#include <fstream>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while(0)
void spin(Uci& e, std::function<bool()> done, int ms=12000) {
 auto end=monotonic_ms()+ms;
 while(!done() && monotonic_ms()<end) {e.tick();usleep(2000);} CHECK(done());
}
int main(int argc,char**argv) {
 try {
  CHECK(argc==2);std::string base=argv[1];
  for(auto mode:{"good","illegal","none","zero","slow","unsupported","crash","timeout","searchtimeout","flood","stderr"}) {
   EngineSettings s; s.executable=base+"/uci-"+mode;
   // Slow emulated ARM hosts need more than the 200 ms used before.
   Uci e(5000);e.start(s,11); spin(e,[&]{return e.ready() || !e.error.empty();});
   if(std::string(mode)=="unsupported" || std::string(mode)=="crash" || std::string(mode)=="timeout") {CHECK(!e.error.empty());continue;}
   CHECK(e.identity=="Fixture UCI");CHECK(e.skill==6); // level 3 mapped to probed range 2..18
   Session game; game.mode="bot"; e.search(game,11);
   if(std::string(mode)=="slow") { e.stop(); e.start(s,12); spin(e,[&]{return e.ready();}); CHECK(!e.take()); e.stop(); }
   else {
    spin(e,[&]{return e.has_result() || !e.error.empty();});
    if(std::string(mode)=="good" || std::string(mode)=="stderr") {auto r=e.take(); CHECK(r && r->generation==11 && r->uci=="e2e4");}
    else CHECK(!e.error.empty());
   }
   e.stop(); spin(e,[&]{return e.reaped();});
  }
  {
    // Only Stockfish remains: old Maia profiles are rejected, and a stale weights path is ignored.
    EngineSettings maia;maia.profile="maia1";maia.executable=base+"/uci-good";
    maia.weights=base+"/missing/weights.pb.gz";
    Uci rejected;rejected.start(maia,21);CHECK(!rejected.error.empty());
    EngineSettings stockfish;stockfish.executable=base+"/uci-good";stockfish.weights=maia.weights;
    Uci compatible;compatible.start(stockfish,22);spin(compatible,[&]{return compatible.ready() || !compatible.error.empty();});
    CHECK(compatible.error.empty());Session game;game.mode="bot";game.engine=stockfish;
    compatible.search(game,22);spin(compatible,[&]{return compatible.has_result() || !compatible.error.empty();});
    auto result=compatible.take();CHECK(result && result->uci=="e2e4");compatible.stop();spin(compatible,[&]{return compatible.reaped();});
  }
  Uci absent; EngineSettings s;s.executable="/nonexistent/machess-stockfish";absent.start(s,1);CHECK(!absent.error.empty());
  {
    // Discovery priority: explicit env, then verified download selection/newest, then system.
    char* tmp=g_dir_make_tmp("machess-discover-XXXXXX",nullptr);CHECK(tmp);
    std::string root=tmp;g_free(tmp);
    std::string xdg=root+"/xdg", eng=xdg+"/machess/engines";
    CHECK(g_mkdir_with_parents((eng+"/stockfish-15.1").c_str(),0700)==0);
    CHECK(g_mkdir_with_parents((eng+"/stockfish-17.1").c_str(),0700)==0);
    auto write_exe=[&](const std::string& path,const std::string& text){
      CHECK(g_file_set_contents(path.c_str(),text.data(),text.size(),nullptr));
      CHECK(chmod(path.c_str(),0755)==0);
    };
    write_exe(eng+"/stockfish-15.1/stockfish","#!/bin/sh\necho 15.1\n");
    write_exe(eng+"/stockfish-17.1/stockfish","#!/bin/sh\necho 17.1\n");
    CHECK(g_setenv("XDG_DATA_HOME",xdg.c_str(),TRUE));
    CHECK(g_setenv("MACHESS_STOCKFISH",(base+"/uci-good").c_str(),TRUE));
    CHECK(Uci::discover()==base+"/uci-good");
    g_unsetenv("MACHESS_STOCKFISH");
    CHECK(Uci::discover()==eng+"/stockfish-17.1/stockfish");
    std::string ini="[engine]\nversion=15.1\npath="+eng+"/stockfish-15.1/stockfish\n";
    CHECK(g_file_set_contents((eng+"/engines.ini").c_str(),ini.data(),ini.size(),nullptr));
    CHECK(chmod((eng+"/engines.ini").c_str(),0600)==0);
    CHECK(Uci::discover()==eng+"/stockfish-15.1/stockfish");
  }
  int status; CHECK(waitpid(-1,&status,WNOHANG)==-1); // no zombie children left
  std::cout<<"UCI: asynchronous chunks/handshake/ranges/legal replies/none/crash/deadlines/flood/stderr/cancel/generations/reap/discover OK\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}
}
