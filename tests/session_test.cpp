#include "session.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
template<class F> void rejects(F f) { bool failed=false; try { f(); } catch (...) { failed=true; } CHECK(failed); }
int main() {
 try {
  std::string dir="/tmp/machess-session-"+std::to_string(getpid());
  SessionStore store(dir);
  CHECK(!store.load());
  Session s; s.mode="bot"; s.human_white=false; s.flipped=true; s.engine.level=8;
  for(auto m:{"g1f3","g8f6","f3g1","f6g8","g1f3","g8f6","f3g1","f6g8"}) s.moves.push_back(m);
  store.save(s); auto r=*store.load();
  CHECK(r.replay().claimable_draw()); CHECK(r.moves==s.moves && !r.human_white && r.flipped && r.engine.level==8);
  struct stat st{}; CHECK(stat((dir+"/session.json").c_str(),&st)==0 && (st.st_mode&0777)==0600);
  Session illegal=s; illegal.moves.push_back("e2e5"); rejects([&]{store.save(illegal);}); CHECK(store.load()->moves==s.moves);
  for(auto pair: {std::pair<const char*,const char*>{"4k3/P7/8/8/8/8/8/4K3 w - - 0 1","a7a8n"},
      {"r3k2r/8/8/8/8/8/8/R3K2R w KQkq - 0 1","e1g1"},
      {"4k3/8/8/3pP3/8/8/8/4K3 w - d6 0 1","e5d6"}}) {
    Session special; special.start_fen=pair.first; special.moves={pair.second}; store.save(special); CHECK(store.load()->replay().fen()==special.replay().fen());
  }
  Session end; end.terminal="resigned"; store.save(end); CHECK(store.load()->terminal=="resigned");
  store.archive(); CHECK(!store.load()); store.save(s);
  unlink((dir+"/session.json").c_str()); symlink("/dev/null",(dir+"/session.json").c_str());
  rejects([&]{store.load();}); rejects([&]{store.save(s);}); unlink((dir+"/session.json").c_str());
  for(auto bad:{"{", "{}", "{\"version\":2}", "[]"}) {
    {std::ofstream f(dir+"/session.json");f<<bad;} chmod((dir+"/session.json").c_str(),0600);
    rejects([&]{store.load();}); rejects([&]{store.save(s);});
    std::ifstream f(dir+"/session.json"); std::string data((std::istreambuf_iterator<char>(f)),{}); CHECK(data==bad);
    unlink((dir+"/session.json").c_str());
  }
  store.save(s);
  // A failed temporary-file creation must leave the last complete record intact.
  chmod(dir.c_str(),0500); rejects([&]{store.save(end);}); CHECK(store.load()->moves==s.moves); chmod(dir.c_str(),0700);
  std::cout<<"session: private atomic history, legal replay, specials/repetition, terminal, corruption and failed writes OK\n";
 } catch(const std::exception&e) {std::cerr<<e.what()<<'\n';return 1;}
}
