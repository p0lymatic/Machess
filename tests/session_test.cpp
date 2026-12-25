#include "session.hpp"
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
#include <sys/wait.h>
#include <sys/resource.h>
#include <csignal>
using namespace machess;
#define CHECK(x) do { if (!(x)) throw std::runtime_error(#x); } while (0)
template<class F> void rejects(F f) { bool failed=false; try { f(); } catch (...) { failed=true; } CHECK(failed); }
int main() {
 try {
  std::string dir="/tmp/machess-session-"+std::to_string(getpid());
  SessionStore store(dir);
  CHECK(!store.load());
  rejects([&]{SessionStore simultaneous(dir);});
  Session s; s.mode="bot"; s.human_white=false; s.flipped=true; s.engine.level=8;
  for(auto m:{"g1f3","g8f6","f3g1","f6g8","g1f3","g8f6","f3g1","f6g8"}) s.moves.push_back(m);
  store.save(s); auto r=*store.load();
  CHECK(r.replay().claimable_draw()); CHECK(r.moves==s.moves && !r.human_white && r.flipped && r.engine.level==8);
  struct stat st{}; CHECK(stat((dir+"/session.json").c_str(),&st)==0 && (st.st_mode&0777)==0600);
  { std::ifstream f(dir+"/session.json"); std::string data((std::istreambuf_iterator<char>(f)),{});
    CHECK(data.find("\"movetime_ms\":1500")!=std::string::npos); }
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
  { std::ifstream f(dir+"/session.json"); std::string good((std::istreambuf_iterator<char>(f)),{});
    std::vector<std::string> invalid;
    invalid.push_back(good.substr(0,good.size()/2));
    auto illegal=good;illegal.replace(illegal.find("g1f3"),4,"g1g5");invalid.push_back(illegal);
    auto type=good;auto p=type.find("\"human_white\":false");type.replace(p,19,"\"human_white\":1");invalid.push_back(type);
    auto duplicate=good;duplicate.insert(1,"\"version\":1,");invalid.push_back(duplicate);
    for(auto& data:invalid) {
      {std::ofstream out(dir+"/session.json");out<<data;}
      rejects([&]{store.load();});rejects([&]{store.save(s);});
      std::ifstream kept(dir+"/session.json");std::string same((std::istreambuf_iterator<char>(kept)),{});CHECK(same==data);
    }
    {std::ofstream out(dir+"/session.json");out<<good;}
  }
  // Version 1 saves still load; the next atomic write migrates to version 2.
  // Old Maia1 saves load as Stockfish at the same level with weights cleared.
  { std::ifstream f(dir+"/session.json");std::string old((std::istreambuf_iterator<char>(f)),{});
    auto replace=[&](const std::string& from,const std::string& to) {
      auto p=old.find(from);CHECK(p!=std::string::npos);old.replace(p,from.size(),to);
    };
    replace("\"profile\":\"stockfish\"","\"profile\":\"maia1\"");
    replace("\"weights\":\"\"","\"weights\":\"/tmp/old-maia.pb.gz\"");
    replace("\"movetime_ms\":1500","\"movetime_ms\":0");
    replace("\"depth\":18","\"depth\":0");
    replace("\"nodes\":150000","\"nodes\":1");
    {std::ofstream out(dir+"/session.json");out<<old;}
    auto migrated=*store.load();
    CHECK(migrated.engine.profile=="stockfish" && migrated.engine.weights.empty() && migrated.engine.level==8);
    CHECK(migrated.moves==s.moves);
    store.save(migrated);
    { std::ifstream f2(dir+"/session.json");std::string saved((std::istreambuf_iterator<char>(f2)),{});
      CHECK(saved.find("\"profile\":\"stockfish\"")!=std::string::npos);
      CHECK(saved.find("\"weights\":\"\"")!=std::string::npos);
      CHECK(saved.find("\"movetime_ms\":1500")!=std::string::npos); }
    store.save(s);
  }
  // Saves written before per-level node caps used nodes=0; they still load.
  { std::ifstream f(dir+"/session.json");std::string old((std::istreambuf_iterator<char>(f)),{});
    auto p=old.find("\"nodes\":150000");CHECK(p!=std::string::npos);old.replace(p,std::string("\"nodes\":150000").size(),"\"nodes\":0");
    {std::ofstream out(dir+"/session.json");out<<old;}
    auto loaded=*store.load();CHECK(loaded.moves==s.moves && loaded.engine.level==8);
    store.save(loaded);
    std::ifstream f2(dir+"/session.json");std::string saved((std::istreambuf_iterator<char>(f2)),{});
    CHECK(saved.find("\"nodes\":150000")!=std::string::npos);
  }
  { std::ifstream f(dir+"/session.json");std::string v1((std::istreambuf_iterator<char>(f)),{});
    v1.replace(v1.find("\"version\":2"),11,"\"version\":1");
    for(auto field:{"server_status","server_winner"}) {
      auto p=v1.find(std::string(",\"")+field+"\":\"\"");CHECK(p!=std::string::npos);
      v1.erase(p,std::string(field).size()+6);
    }
    {std::ofstream out(dir+"/session.json");out<<v1;}
    CHECK(store.load()->moves==s.moves);store.save(s);
  }
  Session confirmed;confirmed.mode="online";confirmed.online_id="abcd1234";confirmed.owner="fixture";
  confirmed.moves={"e2e4"};confirmed.terminal="finished";
  rejects([&]{store.save(confirmed);});confirmed.server_status="resign";confirmed.server_winner="black";
  store.save(confirmed);auto online=*store.load();CHECK(online.moves==confirmed.moves && online.server_winner=="black");
  CHECK(online.replay().fen()==confirmed.replay().fen());store.save(s);
  auto child=fork();CHECK(child>=0);
  if(child==0) {
    signal(SIGXFSZ,SIG_IGN);struct rlimit small{32,32};setrlimit(RLIMIT_FSIZE,&small);
    try {store.save(end);_exit(1);}catch(...) {_exit(0);}
  }
  int status=0;CHECK(waitpid(child,&status,0)==child && WIFEXITED(status) && WEXITSTATUS(status)==0);
  CHECK(store.load()->moves==s.moves);
  for(auto fen:{"4k3/8/8/8/8/8/8/4K3 w K - 0 1", "4k3/8/8/8/8/8/8/4K3 b - e3 0 1"}) {
    Session impossible;impossible.start_fen=fen;rejects([&]{store.save(impossible);});
  }
  // A failed temporary-file creation must leave the last complete record intact.
  chmod(dir.c_str(),0500); rejects([&]{store.save(end);}); CHECK(store.load()->moves==s.moves); chmod(dir.c_str(),0700);
  std::cout<<"session: private atomic history, legal replay, specials/repetition, terminal, corruption and failed writes OK\n";
 } catch(const std::exception&e) {std::cerr<<e.what()<<'\n';return 1;}
}
