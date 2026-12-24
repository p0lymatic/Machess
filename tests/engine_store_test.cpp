#include "engine_store.hpp"
#include <glib.h>
#include <dirent.h>
#include <functional>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <string>
#include <sys/stat.h>
#include <unistd.h>
using namespace machess;
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); } while(0)
template<class F> void rejects(F&& f) { bool rejected=false; try{f();}catch(...){rejected=true;} CHECK(rejected); }
std::string env(const char* key) { auto v=g_getenv(key); CHECK(v&&*v); return v; }
std::string bytes(const std::string& path) {
    std::ifstream f(path,std::ios::binary);
    CHECK(f.good());
    return std::string(std::istreambuf_iterator<char>(f),{});
}
bool exists(const std::string& path) { struct stat st{}; return lstat(path.c_str(),&st)==0; }
void wait(EngineStore& s) {
    auto end=g_get_monotonic_time()+15000000;
    while(s.busy()&&g_get_monotonic_time()<end){s.tick();g_usleep(1000);}
    CHECK(!s.busy());
}
void no_temp(const std::string& dir) {
    DIR* d=opendir(dir.c_str()); CHECK(d);
    while(auto* e=readdir(d)) {
        std::string name=e->d_name;
        if(name=="."||name=="..")continue;
        CHECK(name.find(".tmp")==std::string::npos&&name.find(".part")==std::string::npos);
        if(e->d_type==DT_DIR) {
            DIR* sub=opendir((dir+"/"+name).c_str()); CHECK(sub);
            while(auto* se=readdir(sub)) {
                std::string inner=se->d_name;
                if(inner=="."||inner=="..")continue;
                CHECK(inner.find(".tmp")==std::string::npos&&inner.find(".part")==std::string::npos);
            }
            closedir(sub);
        }
    }
    closedir(d);
}
int main() {
 try {
    char* tmp_raw=g_dir_make_tmp("machess-engines-test-XXXXXX",nullptr);CHECK(tmp_raw);
    std::string tmp=tmp_raw;g_free(tmp_raw);
    std::string good=env("MACHESS_ENGINES_FIXTURE_GOOD");
    // Default directory comes from XDG data dir and is created 0700.
    std::string xdg=tmp+"/xdg";
    CHECK(g_setenv("XDG_DATA_HOME",xdg.c_str(),TRUE));
    {
        EngineStore defaulted("", "amd64", good);
        struct stat st{};
        CHECK(lstat((xdg+"/machess/engines").c_str(),&st)==0&&S_ISDIR(st.st_mode)&&(st.st_mode&0777)==0700);
    }
    // Only strict loopback HTTP endpoints are accepted as fixtures.
    for(auto bad:{"http://example.com","http://127.0.0.1:8080/extra","https://127.0.0.1:8080","http://localhost:8080","http://10.0.0.1:80"})
        rejects([&]{EngineStore x(tmp+"/badendpoint","amd64",bad);});
    std::string dir=tmp+"/engines";
    EngineStore store(dir,"amd64",good);
    struct stat st{};
    CHECK(lstat(dir.c_str(),&st)==0&&S_ISDIR(st.st_mode)&&(st.st_mode&0777)==0700);
    CHECK(store.state()==EngineStoreState::Idle);CHECK(!store.busy());
    CHECK(store.selected().empty()&&store.executable().empty());
    CHECK(store.versions().empty()&&store.installed().empty());
    store.check();wait(store);
    CHECK(store.state()==EngineStoreState::Ready);
    auto& versions=store.versions();
    CHECK(versions.size()==3);
    CHECK(versions[0].version=="17.1"&&versions[1].version=="16.1"&&versions[2].version=="9.0");
    for(auto& a:versions) {
        CHECK(a.arch=="amd64");
        CHECK(a.name=="stockfish-"+a.version+"-amd64");
        CHECK(a.url==good+"/asset/"+a.name);
        CHECK(a.size>0&&a.size<=16u*1024u*1024u);
        CHECK(a.sha256.size()==64);
    }
    CHECK(!store.message().empty());
    EngineStore arm(tmp+"/arm","armhf",good);
    arm.check();wait(arm);
    CHECK(arm.state()==EngineStoreState::Ready);
    CHECK(arm.versions().size()==2);
    CHECK(arm.versions()[0].version=="17.1"&&arm.versions()[1].version=="15.1");
    for(auto& a:arm.versions()) CHECK(a.arch=="armv7"&&a.name=="stockfish-"+a.version+"-armv7");
    std::string expected17="#!/bin/sh\necho stockfish 17.1 amd64\n";
    std::string expected16="#!/bin/sh\necho stockfish 16.1 amd64\n";
    std::string exe=EngineStore::executable_for(dir,"17.1");
    CHECK(exe==dir+"/stockfish-17.1/stockfish");
    CHECK(EngineStore::executable_for(dir,"../17.1").empty());
    CHECK(EngineStore::executable_for("", "17.1").empty());
    CHECK(store.download("17.1"));wait(store);
    CHECK(store.state()==EngineStoreState::Ready);
    CHECK(lstat(exe.c_str(),&st)==0&&S_ISREG(st.st_mode)&&(st.st_mode&0777)==0755);
    CHECK(bytes(exe)==expected17);
    CHECK(store.installed().size()==1&&store.installed()[0]=="17.1");
    CHECK(store.selected().empty());
    CHECK(store.download("16.1"));wait(store);
    CHECK(store.state()==EngineStoreState::Ready);
    CHECK(bytes(EngineStore::executable_for(dir,"16.1"))==expected16);
    CHECK(store.installed().size()==2&&store.installed()[0]=="17.1"&&store.installed()[1]=="16.1");
    // Re-download replaces the verified binary.
    CHECK(store.download("17.1"));wait(store);
    CHECK(store.state()==EngineStoreState::Ready);
    CHECK(bytes(exe)==expected17);
    CHECK(lstat(exe.c_str(),&st)==0&&(st.st_mode&0777)==0755);
    CHECK(!store.download("99.9"));
    CHECK(store.state()==EngineStoreState::Error);
    store.check();wait(store);
    CHECK(store.state()==EngineStoreState::Ready);
    CHECK(store.select("17.1"));
    CHECK(store.selected()=="17.1");
    CHECK(store.executable()==exe);
    std::string ini=dir+"/engines.ini";
    CHECK(lstat(ini.c_str(),&st)==0&&S_ISREG(st.st_mode)&&(st.st_mode&0777)==0600);
    {
        auto text=bytes(ini);
        auto k=g_key_file_new();
        CHECK(g_key_file_load_from_data(k,text.data(),text.size(),G_KEY_FILE_NONE,nullptr));
        gchar* v=g_key_file_get_string(k,"engine","version",nullptr);
        gchar* p=g_key_file_get_string(k,"engine","path",nullptr);
        CHECK(v&&std::string(v)=="17.1");
        CHECK(p&&std::string(p)==exe);
        g_free(v);g_free(p);g_key_file_unref(k);
    }
    {
        EngineStore reopened(dir,"amd64",good);
        CHECK(reopened.selected()=="17.1");
        CHECK(reopened.executable()==exe);
        CHECK(reopened.installed().size()==2);
    }
    CHECK(!store.select("99.9"));
    CHECK(!store.select("../17.1"));
    CHECK(store.selected()=="17.1");
    {
        EngineStore fresh(tmp+"/fresh","amd64",good);
        CHECK(fresh.selected().empty()&&fresh.executable().empty());
    }
    // Invalid manifests and HTTP errors reject at check().
    for(auto scenario:{"missing","badjson","duplicatekey","badtype","traversalversion","traversalname","badurl","toobig"}) {
        std::string key=std::string("MACHESS_ENGINES_FIXTURE_")+scenario;
        for(auto& c:key) c=char(g_ascii_toupper(c));
        EngineStore x(tmp+"/check-"+scenario,"amd64",env(key.c_str()));
        x.check();wait(x);
        CHECK(x.state()==EngineStoreState::Error);
        CHECK(!x.message().empty());
        CHECK(x.versions().empty());
    }
    EngineStore wrongarch(tmp+"/wrongarch","amd64",env("MACHESS_ENGINES_FIXTURE_WRONGARCH"));
    wrongarch.check();wait(wrongarch);
    CHECK(wrongarch.state()==EngineStoreState::Ready);
    CHECK(wrongarch.versions().empty());
    CHECK(!wrongarch.message().empty());
    // Unsafe directory trees and unknown architectures.
    CHECK(symlink(dir.c_str(),(tmp+"/link").c_str())==0);
    rejects([&]{EngineStore x(tmp+"/link","amd64",good);});
    CHECK(mkdir((tmp+"/open").c_str(),0777)==0&&chmod((tmp+"/open").c_str(),0777)==0);
    rejects([&]{EngineStore x(tmp+"/open","amd64",good);});
    CHECK(mkdir((tmp+"/fixed").c_str(),0755)==0&&chmod((tmp+"/fixed").c_str(),0755)==0);
    rejects([&]{EngineStore x(tmp+"/fixed","amd64",good);});
    EngineStore badarch(tmp+"/badarch","armel",good);
    badarch.check();
    CHECK(badarch.state()==EngineStoreState::Error&&!badarch.busy());
    // Bad hash, bad size, foreign redirect and 404 never publish a binary.
    for(auto scenario:{"badsha","badsize","redirect","missingasset"}) {
        std::string key=std::string("MACHESS_ENGINES_FIXTURE_")+scenario;
        for(auto& c:key) c=char(g_ascii_toupper(c));
        std::string badroot=tmp+"/"+scenario;
        EngineStore x(badroot,"amd64",env(key.c_str()));
        x.check();wait(x);
        CHECK(x.state()==EngineStoreState::Ready);
        CHECK(!x.versions().empty());
        CHECK(x.download("17.1"));wait(x);
        CHECK(x.state()==EngineStoreState::Error);
        CHECK(!exists(EngineStore::executable_for(badroot,"17.1")));
        no_temp(badroot);
    }
    {
        EngineStore x(dir,"amd64",env("MACHESS_ENGINES_FIXTURE_BADSHA"));
        x.check();wait(x);
        CHECK(x.state()==EngineStoreState::Ready);
        CHECK(x.download("17.1"));wait(x);
        CHECK(x.state()==EngineStoreState::Error);
        CHECK(bytes(exe)==expected17);
        CHECK(lstat(exe.c_str(),&st)==0&&(st.st_mode&0777)==0755);
        CHECK(x.installed().size()==2);
        no_temp(dir);
    }
    // Cancel interrupts a partial download and removes temporary files.
    {
        std::string partdir=tmp+"/partial";
        EngineStore part(partdir,"amd64",env("MACHESS_ENGINES_FIXTURE_PARTIAL"));
        part.check();wait(part);
        CHECK(part.state()==EngineStoreState::Ready);
        CHECK(part.download("17.1"));
        auto deadline=g_get_monotonic_time()+5000000;
        while(part.progress()==0&&part.busy()&&g_get_monotonic_time()<deadline){part.tick();g_usleep(1000);}
        CHECK(part.busy());
        CHECK(part.progress()>0&&part.progress()<1);
        part.cancel();
        CHECK(part.state()==EngineStoreState::Cancelled);
        wait(part);
        CHECK(part.state()==EngineStoreState::Cancelled);
        CHECK(!exists(EngineStore::executable_for(partdir,"17.1")));
        no_temp(partdir);
    }
    std::cout<<"engine store manifest/download/select/security/cancel fixtures OK\n";
    return 0;
 }catch(const std::exception& e){std::cerr<<e.what()<<"\n";return 1;}
}
