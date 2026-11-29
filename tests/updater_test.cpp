#include "updater.hpp"
#include "version.hpp"
#include <glib.h>
#include <sys/stat.h>
#include <unistd.h>
#include <iostream>
#include <fstream>
#include <dirent.h>
#include <stdexcept>
using namespace machess;
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); } while(0)
void rejects(const std::function<void()>& f) { bool rejected=false; try{f();}catch(...){rejected=true;} CHECK(rejected); }
int main(int argc,char**argv) {
 try {
    CHECK(update_newer("0.3.0","0.2.9")); CHECK(!update_newer("0.2.0","0.2.0"));
    CHECK(!update_newer("0.1.9","0.2.0"));
    for(auto s:{"v0.3.0","0.3","00.3.0","0.3.0-rc1","0.3.0\n","1.2.9999999999"}) rejects([&]{update_newer(s,"0.2.0");});
    CHECK(update_asset_url("https://github.com/p0lymatic/Machess/releases/download/v0.3.0/machess-update.json", "0.3.0", "machess-update.json"));
    for(auto s:{"file:///tmp/x", "https://github.com.evil/p0lymatic/Machess/releases/download/v0.3.0/x", "https://x@github.com/p0lymatic/Machess/releases/download/v0.3.0/x", "https://github.com/p0lymatic/Machess/releases/download/v0.3.0/../x"}) CHECK(!update_asset_url(s,"0.3.0","x"));
    CHECK(update_redirect_url("https://release-assets.githubusercontent.com/github-production-release-asset/1/abc?sig=x"));
    CHECK(!update_redirect_url("https://evil.example/x")); CHECK(!update_redirect_url("http://release-assets.githubusercontent.com/a"));
    CHECK(!update_redirect_url("https://release-assets.githubusercontent.com@evil.example/a"));
    CHECK(argc==2);std::string base=argv[1];
    char* tmp=g_dir_make_tmp("machess-updates-test-XXXXXX",nullptr);CHECK(tmp);std::string dir=tmp;g_free(tmp);
    std::ofstream(dir+"/game.json")<<"durable game bytes\n";
    auto bytes=[&]{std::ifstream f(dir+"/game.json");return std::string(std::istreambuf_iterator<char>(f),{});};
    auto before=bytes();
    auto wait=[](Updater& u){auto end=g_get_monotonic_time()+15000000;while(u.busy()&&g_get_monotonic_time()<end){u.tick();g_usleep(1000);}CHECK(!u.busy());};
    Updater u(dir+"/updates","desktop","amd64",base);
    CHECK(u.automatic());u.set_automatic(false);CHECK(!u.startup(100000));CHECK(!Updater(dir+"/updates","desktop","amd64",base).automatic());u.set_automatic(true);
    CHECK(u.startup(100000));CHECK(!u.startup(100001));wait(u);CHECK(u.state()==UpdateState::Available);CHECK(u.offer().version=="0.3.0");
    CHECK(!Updater(dir+"/updates","desktop","amd64",base).startup(100002));
    u.download();wait(u);CHECK(u.state()==UpdateState::Ready);
    struct stat st{};CHECK(lstat(u.package_path().c_str(),&st)==0 && S_ISREG(st.st_mode) && (st.st_mode&0777)==0600);
    CHECK(lstat((dir+"/updates").c_str(),&st)==0 && (st.st_mode&0777)==0700);
    bool dispatched=false;CHECK(u.install([&](const std::string& path){CHECK(path==u.package_path());dispatched=true;return true;}));CHECK(dispatched);
    CHECK(bytes()==before);
    // Every fixture uses the production parser/transport/cache with only a loopback endpoint injected.
    for(auto scenario:{"none","old","draft","pre","malformed","duplicate","badurl","wrongarch","badmanifest","badhash","badlength","badmetadata","redirect","rate","tls"}) {
        Updater x(dir+"/"+scenario,"desktop","amd64",base+"/"+scenario);
        x.check();wait(x);
        std::string s=scenario;
        if(s=="none") CHECK(x.state()==UpdateState::NoRelease);
        else if(s=="old"||s=="draft"||s=="pre") CHECK(x.state()==UpdateState::Current);
        else if(s=="wrongarch") CHECK(x.state()==UpdateState::Unsupported);
        else if(s=="badhash"||s=="badlength"||s=="badmetadata"||s=="redirect") {CHECK(x.state()==UpdateState::Available);x.download();wait(x);CHECK(x.state()==UpdateState::Error);CHECK(x.package_path().empty());}
        else CHECK(x.state()==UpdateState::Error);
        if(s=="rate"){x.check();CHECK(!x.busy());CHECK(x.state()==UpdateState::Error);}
        CHECK(bytes()==before);
    }
    Updater partial(dir+"/partial","desktop","amd64",base+"/partial");partial.check();wait(partial);partial.download();
    auto deadline=g_get_monotonic_time()+3000000;
    while(partial.progress()==0&&g_get_monotonic_time()<deadline){partial.tick();g_usleep(1000);}
    CHECK(partial.progress()>0);partial.cancel();wait(partial);CHECK(partial.package_path().empty());
    auto entries=g_dir_open((dir+"/partial").c_str(),0,nullptr);CHECK(entries);while(auto name=g_dir_read_name(entries))CHECK(std::string(name).find(".part")==std::string::npos&&std::string(name).find(".deb")==std::string::npos);g_dir_close(entries);
    Updater tamper(dir+"/tamper","desktop","amd64",base);tamper.check();wait(tamper);tamper.download();wait(tamper);CHECK(tamper.state()==UpdateState::Ready);
    CHECK(unlink(tamper.package_path().c_str())==0);CHECK(symlink((dir+"/game.json").c_str(),tamper.package_path().c_str())==0);
    bool unsafe_dispatch=false;CHECK(!tamper.install([&](const std::string&){unsafe_dispatch=true;return true;}));CHECK(!unsafe_dispatch);CHECK(bytes()==before);
    Updater arm(dir+"/arm","leste","armhf",base);arm.check();wait(arm);CHECK(arm.state()==UpdateState::Unsupported);
    Updater abi(dir+"/abi","leste","armel",base);abi.check();CHECK(abi.state()==UpdateState::Unsupported);
    u.check();wait(u);u.download();u.cancel();wait(u);CHECK(u.state()==UpdateState::Cancelled);CHECK(bytes()==before);
    // Cancel and replace pending work; stale completion cannot restore an offer.
    Updater slow(dir+"/slow","desktop","amd64",base+"/slow");slow.check();slow.cancel();slow.check();slow.cancel();wait(slow);CHECK(slow.state()==UpdateState::Cancelled);
    CHECK(symlink((dir+"/updates").c_str(),(dir+"/link").c_str())==0);
    rejects([&]{Updater unsafe(dir+"/link","desktop","amd64",base);});
    CHECK(mkdir((dir+"/writable").c_str(),0777)==0);CHECK(chmod((dir+"/writable").c_str(),0777)==0);
    rejects([&]{Updater unsafe(dir+"/writable/child","desktop","amd64",base);});
    CHECK(mkdir((dir+"/permissions").c_str(),0755)==0);CHECK(chmod((dir+"/permissions").c_str(),0755)==0);
    rejects([&]{Updater unsafe(dir+"/permissions","desktop","amd64",base);});
    std::cout<<"updater version/URL/target/HTTP/digest/cache/cancel/installer/save fixtures OK\n";
    return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
