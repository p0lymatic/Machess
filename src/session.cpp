#include "session.hpp"
#include <json-glib/json-glib.h>
#include <algorithm>
#include <cerrno>
#include <fcntl.h>
#include <stdexcept>
#include <sstream>
#include <set>
#include <sys/file.h>
#include <sys/stat.h>
#include <unistd.h>
namespace machess {
bool confirmed_finish(const std::string& status, const std::string& winner) {
    if(winner!="" && winner!="white" && winner!="black") return false;
    if(status=="mate" || status=="resign" || status=="cheat") return !winner.empty();
    if(status=="draw" || status=="stalemate" || status=="insufficientMaterialClaim") return winner.empty();
    return status=="outoftime" || status=="timeout" || status=="variantEnd" || status=="unknownFinish";
}
ThinkLimit think_limit(int l) {
    // Bounded per level: even the lowest levels must not search for long or deep
    // on a single-core N900. The node cap is a hard backstop next to movetime/depth.
    static const ThinkLimit levels[]={
        {50,1,200},{80,2,600},{120,4,2000},{200,6,5000},
        {350,8,12000},{600,11,25000},{900,14,50000},{1500,18,150000}};
    if(l<1 || l>8) throw std::runtime_error("Неверный уровень");
    return levels[l-1];
}
static ThinkLimit legacy_think_limit(int l) {
    // Saved games written before nodes were persisted; kept readable on upgrade.
    static const ThinkLimit levels[]={
        {80,2,0},{120,4,0},{180,6,0},{280,8,0},
        {450,10,0},{700,12,0},{1000,15,0},{1500,18,0}};
    return levels[l-1];
}

namespace {
constexpr size_t limit = 128 * 1024;
void require(bool ok) { if (!ok) throw std::runtime_error("Не удалось прочитать или сохранить партию"); }
bool safe_text(const std::string& s, size_t max) {
    return s.size()<=max && std::none_of(s.begin(),s.end(),[](unsigned char c){return c<32 || c==127;});
}
void private_file(int fd) {
    struct stat s{};
    require(fd>=0 && fstat(fd,&s)==0 && S_ISREG(s.st_mode) && s.st_uid==getuid() && !(s.st_mode&0077) && s.st_nlink==1);
}
std::string str(JsonObject* o,const char* k, size_t max=1024) {
    auto n=json_object_get_member(o,k);
    require(n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n)==G_TYPE_STRING);
    std::string s=json_node_get_string(n); require(safe_text(s,max)); return s;
}
int number(JsonObject* o,const char* k) {
    auto n=json_object_get_member(o,k); require(n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n)==G_TYPE_INT64);
    auto v=json_node_get_int(n); require(v>=0 && v<=1000000000); return int(v);
}
bool boolean(JsonObject* o,const char* k) {
    auto n=json_object_get_member(o,k); require(n && JSON_NODE_HOLDS_VALUE(n) && json_node_get_value_type(n)==G_TYPE_BOOLEAN); return json_node_get_boolean(n);
}
void write_all(int fd, const std::string& s) {
    size_t off=0;
    while(off<s.size()) { auto n=write(fd,s.data()+off,s.size()-off); if(n<0 && errno==EINTR) continue; require(n>0); off+=n; }
}
}
bool Session::completed() const {
    if(mode=="online") return terminal=="finished" && confirmed_finish(server_status,server_winner);
    return terminal!="playing" || !replay().outcome().empty();
}
Board Session::replay(std::vector<std::string>* sans) const {
    require(mode=="local" || mode=="bot" || mode=="online");
    require(terminal=="playing" || terminal=="draw" || terminal=="resigned" || terminal=="finished");
    require(engine.level>=1 && engine.level<=8 && engine.profile=="stockfish");
    for(const auto& s:{engine.executable,engine.weights,engine.identity,online_id,owner,server_status,server_winner}) require(safe_text(s,4096));
    require(online_id.size()<=64 && owner.size()<=64);
    bool confirmed=mode=="online" && terminal=="finished" && confirmed_finish(server_status,server_winner);
    require(mode!="online" || (!online_id.empty() && (confirmed || (moves.empty() && terminal=="playing" && server_status.empty() && server_winner.empty()))));
    require(mode=="online" || (server_status.empty() && server_winner.empty()));
    require(safe_text(start_fen,128) && moves.size()<=4096);
    Board b=Board::from_fen(start_fen);
    // FEN parser normalizes; reject noncanonical and impossible starting positions.
    require(b.fen()==start_fen && !b.in_check(!b.white()));
    std::istringstream fen(start_fen);std::string placement,turn,rights,ep;int half,full;
    fen>>placement>>turn>>rights>>ep>>half>>full;require(half<=10000 && full<=100000);
    for(auto right:std::string("KQkq")) if(rights.find(right)!=std::string::npos) {
        bool white=right=='K' || right=='Q';bool king=right=='K' || right=='k';
        require(b.at(white?4:60)==(white?'K':'k') && b.at((white?0:56)+(king?7:0))==(white?'R':'r'));
    }
    if(ep!="-") {
        int target=square(ep),delta=b.white()?-8:8;
        require(b.at(target)=='.' && b.at(target+delta)==(b.white()?'p':'P') && b.at(target-delta)=='.' && half==0);
    }
    for(bool white:{true,false}) {
        int pieces=0,pawns=0;
        for(int sq=0;sq<64;sq++) {auto p=b.at(sq);if(p!='.' && bool(std::isupper(p))==white){pieces++;if(p=='P'||p=='p')pawns++;}}
        require(pieces<=16 && pawns<=8);
    }
    if(sans) sans->clear();
    for(const auto& u:moves) {
        require(u.size()>=4 && u.size()<=5 && b.outcome().empty());
        auto m=b.find(u); require(bool(m));
        if(sans) sans->push_back(b.san(*m));
        require(b.play(*m));
    }
    require(terminal!="draw" || b.claimable_draw() || !b.outcome().empty());
    require(terminal!="finished" || confirmed || !b.outcome().empty());
    return b;
}
SessionStore::SessionStore(const std::string& path) {
    require(!path.empty() && path[0]=='/');
    int fd=open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC); require(fd>=0);
    size_t pos=1;
    try {
        while(pos<path.size()) {
            auto end=path.find('/',pos); auto part=path.substr(pos,end==std::string::npos?end:end-pos);
            require(!part.empty() && part!="." && part!="..");
            if(mkdirat(fd,part.c_str(),0700)<0) require(errno==EEXIST);
            int next=openat(fd,part.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC); require(next>=0);
            close(fd); fd=next;
            if(end==std::string::npos) break;
            pos=end+1;
        }
        struct stat s{}; require(fstat(fd,&s)==0 && s.st_uid==getuid() && !(s.st_mode&0077));
        dir_=fd; fd=-1;
        lock_=openat(dir_,"lock",O_CREAT|O_RDWR|O_CLOEXEC|O_NOFOLLOW,0600);
        private_file(lock_); require(flock(lock_,LOCK_EX|LOCK_NB)==0);
    } catch(...) { if(fd>=0) close(fd); if(lock_>=0) close(lock_); if(dir_>=0) close(dir_); throw; }
}
SessionStore::~SessionStore() { if(lock_>=0) close(lock_); if(dir_>=0) close(dir_); }
std::optional<Session> SessionStore::load() const {
    int fd=openat(dir_,"session.json",O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0 && errno==ENOENT) return {};
    std::string data;
    try {
        private_file(fd);
        char buf[4096];
        for(;;) { auto n=read(fd,buf,sizeof(buf)); if(n<0 && errno==EINTR) continue; require(n>=0); if(!n) break; data.append(buf,n); require(data.size()<=limit); }
        close(fd); fd=-1;
    } catch(...) { if(fd>=0) close(fd); throw; }
    auto parser=json_parser_new();
    struct Members {std::set<std::string> names;bool duplicate=false;} members;
    g_signal_connect(parser,"object-member",G_CALLBACK(+[](JsonParser*,JsonObject*,const gchar* name,gpointer data) {
        auto m=static_cast<Members*>(data);if(!m->names.insert(name).second)m->duplicate=true;
    }),&members);
    try {
        require(json_parser_load_from_data(parser,data.data(),data.size(),nullptr) && !members.duplicate);
        auto root=json_parser_get_root(parser); require(root && JSON_NODE_HOLDS_OBJECT(root));
        auto o=json_node_get_object(root); auto version=number(o,"version");
        require((version==1 && json_object_get_size(o)==17) || (version==2 && json_object_get_size(o)==19));
        Session s;
        s.mode=str(o,"mode"); s.start_fen=str(o,"fen",128); s.terminal=str(o,"terminal");
        s.human_white=boolean(o,"human_white"); s.flipped=boolean(o,"flipped");
        s.engine.profile=str(o,"profile"); s.engine.executable=str(o,"executable",4096);
        s.engine.weights=str(o,"weights",4096); s.engine.identity=str(o,"identity",4096); s.engine.level=number(o,"level");
        // Old Maia saves migrate to Stockfish while keeping the chosen level.
        bool legacy_maia=s.engine.profile=="maia1";
        auto limits=think_limit(s.engine.level);
        auto saved_ms=number(o,"movetime_ms"),saved_depth=number(o,"depth"),saved_nodes=number(o,"nodes");
        if(legacy_maia) require(saved_ms==0 && saved_depth==0 && saved_nodes==1);
        else {
            auto old=legacy_think_limit(s.engine.level);
            require((saved_ms==limits.milliseconds && saved_depth==limits.depth && saved_nodes==limits.nodes) ||
                    (saved_ms==old.milliseconds && saved_depth==old.depth && saved_nodes==0));
        }
        if(legacy_maia) {s.engine.profile="stockfish";s.engine.weights.clear();}
        require(s.engine.profile=="stockfish");
        s.online_id=str(o,"online_id",64); s.owner=str(o,"owner",64);
        if(version==2) {s.server_status=str(o,"server_status",32);s.server_winner=str(o,"server_winner",8);}
        auto n=json_object_get_member(o,"moves"); require(n && JSON_NODE_HOLDS_ARRAY(n));
        auto a=json_node_get_array(n); require(json_array_get_length(a)<=4096);
        for(guint i=0;i<json_array_get_length(a);i++) {
            auto v=json_array_get_element(a,i); require(JSON_NODE_HOLDS_VALUE(v) && json_node_get_value_type(v)==G_TYPE_STRING);
            s.moves.emplace_back(json_node_get_string(v));
        }
        s.replay(); g_object_unref(parser); return s;
    } catch(...) { g_object_unref(parser); throw; }
}
void SessionStore::save(const Session& s, bool replace) const {
    s.replay();
    if (!replace) load();
    else {
        int old=openat(dir_,"session.json",O_RDONLY|O_NONBLOCK|O_NOFOLLOW|O_CLOEXEC);
        if(old<0) require(errno==ENOENT);
        else {
            int backup=-1; std::string name;
            try {
                private_file(old);
                auto uuid=g_uuid_string_random();name=std::string("archive-")+uuid+".json";g_free(uuid);
                backup=openat(dir_,name.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600);require(backup>=0);
                char buf[4096];size_t total=0;
                for(;;) {auto n=read(old,buf,sizeof(buf));if(n<0 && errno==EINTR)continue;require(n>=0);if(!n)break;total+=n;require(total<=limit);write_all(backup,std::string(buf,n));}
                require(fsync(backup)==0);close(backup);backup=-1;close(old);old=-1;require(fsync(dir_)==0);
            } catch(...) {if(old>=0)close(old);if(backup>=0)close(backup);if(!name.empty())unlinkat(dir_,name.c_str(),0);throw;}
        }
    } // Never overwrite a damaged or unsafe existing record.
    auto o=json_object_new();
    json_object_set_int_member(o,"version",2);
    for(const auto& kv:std::vector<std::pair<const char*,std::string>>{{"mode",s.mode},{"fen",s.start_fen},{"terminal",s.terminal},
        {"profile",s.engine.profile},{"executable",s.engine.executable},{"weights",s.engine.weights},{"identity",s.engine.identity},{"online_id",s.online_id},{"owner",s.owner},{"server_status",s.server_status},{"server_winner",s.server_winner}})
        json_object_set_string_member(o,kv.first,kv.second.c_str());
    json_object_set_boolean_member(o,"human_white",s.human_white); json_object_set_boolean_member(o,"flipped",s.flipped);
    json_object_set_int_member(o,"level",s.engine.level);
    auto limits=think_limit(s.engine.level);
    json_object_set_int_member(o,"movetime_ms",limits.milliseconds);
    json_object_set_int_member(o,"depth",limits.depth);
    json_object_set_int_member(o,"nodes",limits.nodes);
    auto a=json_array_new(); for(auto& m:s.moves) json_array_add_string_element(a,m.c_str()); json_object_set_array_member(o,"moves",a);
    auto n=json_node_new(JSON_NODE_OBJECT); json_node_take_object(n,o);
    gsize len=0; auto raw=json_to_string(n,FALSE); std::string data(raw); g_free(raw); json_node_free(n); (void)len;
    require(data.size()<=limit);
    std::string tmp;
    int fd=-1;
    try {
        for(int i=0;i<32 && fd<0;i++) { auto uuid=g_uuid_string_random(); tmp=std::string(".save-")+uuid; g_free(uuid); fd=openat(dir_,tmp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_CLOEXEC|O_NOFOLLOW,0600); if(fd<0) require(errno==EEXIST); }
        require(fd>=0); write_all(fd,data); require(fsync(fd)==0); int old=fd; fd=-1; require(close(old)==0);
        require(renameat(dir_,tmp.c_str(),dir_,"session.json")==0); require(fsync(dir_)==0);
    } catch(...) { if(fd>=0) close(fd); if(!tmp.empty()) unlinkat(dir_,tmp.c_str(),0); throw; }
}
void SessionStore::archive() const {
    int fd=openat(dir_,"session.json",O_RDONLY|O_NONBLOCK|O_CLOEXEC|O_NOFOLLOW);
    if(fd<0 && errno==ENOENT) return;
    try { private_file(fd); close(fd); } catch(...) { if(fd>=0) close(fd); throw; }
    auto uuid=g_uuid_string_random(); std::string name=std::string("archive-")+uuid+".json"; g_free(uuid);
    require(renameat(dir_,"session.json",dir_,name.c_str())==0 && fsync(dir_)==0);
}
} // namespace machess
