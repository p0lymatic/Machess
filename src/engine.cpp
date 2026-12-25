#include "engine.hpp"
#include <glib.h>
#include <algorithm>
#include <cerrno>
#include <vector>
#include <csignal>
#include <dirent.h>
#include <fcntl.h>
#include <sstream>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/prctl.h>
#include <sys/resource.h>
#include <sys/stat.h>
#include <sys/wait.h>
#include <unistd.h>
namespace machess {
namespace {
bool safe(const std::string& s) {return s.size()<4096 && s.find_first_of("\r\n") == std::string::npos && s.find('\0')==std::string::npos;}
void close_fd(int& fd) {if(fd>=0) close(fd);fd=-1;}
void nonblock(int fd) { fcntl(fd,F_SETFL,fcntl(fd,F_GETFL)|O_NONBLOCK); }
bool engine_version(const std::string& v) {
    bool digit=false;
    for(char c:v) {
        if(c>='0'&&c<='9') {digit=true;continue;}
        if(c=='.'&&digit) {digit=false;continue;}
        return false;
    }
    return digit && v.find('.')!=std::string::npos;
}
std::vector<std::string> engine_parts(const std::string& v) {
    std::vector<std::string> parts;std::string cur;
    for(char c:v) {if(c=='.') {parts.push_back(cur);cur.clear();} else cur.push_back(c);}
    parts.push_back(cur);
    for(auto& p:parts) {auto n=p.find_first_not_of('0');p=n==std::string::npos?"0":p.substr(n);}
    return parts;
}
int compare_versions(const std::string& a,const std::string& b) {
    auto x=engine_parts(a),y=engine_parts(b);
    while(x.size()<3)x.push_back("0");
    while(y.size()<3)y.push_back("0");
    for(size_t i=0;i<3;++i) {
        if(x[i].size()!=y[i].size())return x[i].size()<y[i].size()?-1:1;
        if(x[i]!=y[i])return x[i]<y[i]?-1:1;
    }
    return 0;
}
bool engine_newer(const std::string& a,const std::string& b) {
    int c=compare_versions(a,b);
    return c!=0?c>0:a>b;
}
std::string downloaded_stockfish() {
    const char* base=g_get_user_data_dir();
    if(!base||!*base)return {};
    std::string dir=std::string(base)+"/machess/engines";
    auto executable=[&](const std::string& version) {
        if(!engine_version(version))return std::string{};
        auto path=dir+"/stockfish-"+version+"/stockfish";
        return access(path.c_str(),X_OK)==0?path:std::string{};
    };
    gchar* data=nullptr;gsize length=0;
    if(g_file_get_contents((dir+"/engines.ini").c_str(),&data,&length,nullptr)) {
        std::string chosen;
        auto k=g_key_file_new();
        if(g_key_file_load_from_data(k,data,length,G_KEY_FILE_NONE,nullptr)) {
            auto version=g_key_file_get_string(k,"engine","version",nullptr);
            if(version)chosen=executable(version);
            g_free(version);
        }
        g_key_file_unref(k);g_free(data);
        if(!chosen.empty())return chosen;
    }
    DIR* d=opendir(dir.c_str());
    if(!d)return {};
    std::vector<std::string> versions;
    while(auto* e=readdir(d)) {
        std::string name=e->d_name;
        if(name.rfind("stockfish-",0)!=0)continue;
        auto version=name.substr(10);
        if(!executable(version).empty())versions.push_back(version);
    }
    closedir(d);
    if(versions.empty())return {};
    std::sort(versions.begin(),versions.end(),[](const std::string& a,const std::string& b) {
        return engine_newer(a,b);
    });
    return executable(versions.front());
}
}
std::string Uci::discover() {
    if(auto env=g_getenv("MACHESS_STOCKFISH"); env&&*env && access(env,X_OK)==0)
        return env;
    auto downloaded=downloaded_stockfish();
    if(!downloaded.empty())return downloaded;
    auto p=g_find_program_in_path("stockfish");
    if(p) {std::string s=p;g_free(p);return s;}
    return access("/usr/games/stockfish",X_OK)==0?"/usr/games/stockfish":"";
}
void Uci::send(const std::string& s) {
    if(pending_.size()+s.size()>65536) throw std::runtime_error("Слишком длинная команда UCI");
    pending_+=s+"\n";
}
void Uci::stop() {
    ++generation_; result_.reset(); evaluation_.reset(); analysis_lines_.clear(); phase_=Phase::Off;
    if(pid_>0) {
        // Best effort graceful commands, then terminate. No output can enter the next search.
        const char commands[]="stop\nquit\n";
        if(input_>=0) ::send(input_,commands,sizeof(commands)-1,MSG_NOSIGNAL|MSG_DONTWAIT);
        kill(pid_,SIGTERM); retiring_.push_back(pid_); pid_=-1;
    }
    close_fd(input_);close_fd(output_);close_fd(stderr_);
    pending_.clear();buffer_.clear();
}
Uci::~Uci() {
    stop();
    // SIGKILL makes destruction bounded even for an engine ignoring stop/quit/TERM.
    for(auto p:retiring_) {kill(p,SIGKILL); while(waitpid(p,nullptr,0)<0 && errno==EINTR) {} }
}
void Uci::fail(const std::string& s) {stop();error=s;}
void Uci::start(const EngineSettings& s,unsigned gen,bool analysis) {
    stop();error.clear();identity.clear();options_.clear();skill=0;settings_=s;generation_=gen;analysis_=analysis;
    try {
        think_limit(s.level);
        if(s.profile!="stockfish") throw std::runtime_error("Поддерживается только Stockfish");
        std::string exe=s.executable.empty()?discover():s.executable;
        if(!safe(exe) || exe.empty() || access(exe.c_str(),X_OK)!=0) throw std::runtime_error("Движок не найден. Выберите исполняемый файл");
        if(retiring_.size()>8) throw std::runtime_error("Дождитесь остановки движка");
        int in[2],out[2],err[2];
        if(socketpair(AF_UNIX,SOCK_STREAM|SOCK_CLOEXEC,0,in)<0) throw std::runtime_error("Не удалось запустить движок");
        if(pipe2(out,O_CLOEXEC)<0) {close(in[0]);close(in[1]);throw std::runtime_error("Не удалось запустить движок");}
        if(pipe2(err,O_CLOEXEC)<0) {close(in[0]);close(in[1]);close(out[0]);close(out[1]);throw std::runtime_error("Не удалось запустить движок");}
        auto parent=getpid();
        auto p=fork();
        if(p==0) {
            prctl(PR_SET_PDEATHSIG, SIGKILL);
            if(getppid()!=parent) _exit(127);
            // Keep the UI responsive on single-core devices while the engine searches.
            setpriority(PRIO_PROCESS,0,10);
            dup2(in[1],0);dup2(out[1],1);dup2(err[1],2);
            close(in[0]);close(in[1]);close(out[0]);close(out[1]);close(err[0]);close(err[1]);
            execl(exe.c_str(),exe.c_str(),static_cast<char*>(nullptr));_exit(127);
        }
        close(in[1]);close(out[1]);close(err[1]);
        if(p<0) {close(in[0]);close(out[0]);close(err[0]);throw std::runtime_error("Не удалось запустить движок");}
        pid_=p;input_=in[0];output_=out[0];stderr_=err[0];
        nonblock(input_);nonblock(output_);nonblock(stderr_);
        phase_=Phase::Uci;deadline_=monotonic_ms()+handshake_ms_;send("uci");
    } catch(const std::exception& e) {fail(e.what());}
}
void Uci::configure() {
    auto set=[&](const std::string& name,const std::string& value,const std::string& type) {
        auto i=options_.find(name);
        if(i==options_.end() || i->second.type!=type) throw std::runtime_error("Движок не поддерживает профиль: "+name);
        send("setoption name "+name+" value "+value);
    };
    auto spin=[&](const std::string& name,int value) {
        auto i=options_.find(name);
        if(i==options_.end() || i->second.type!="spin" || i->second.min>value || i->second.max<value)
            throw std::runtime_error("Движок не поддерживает лимит: "+name);
        set(name,std::to_string(value),"spin");
    };
    auto i=options_.find("Skill Level");
    if(i==options_.end() || i->second.type!="spin" || i->second.min<0 || i->second.max>1000 || i->second.max-i->second.min<7) throw std::runtime_error("Нужен Stockfish с Skill Level");
    skill=analysis_?i->second.max:i->second.min+(i->second.max-i->second.min)*(settings_.level-1)/7;
    spin("Threads",1);spin("Hash",4);set("Ponder","false","check");
    if(options_.count("UCI_LimitStrength")) set("UCI_LimitStrength","false","check");
    spin("Skill Level",skill);
    if(analysis_ && options_.count("MultiPV")) spin("MultiPV",1);
    send("ucinewgame");send("isready");phase_=Phase::ReadyWait;deadline_=monotonic_ms()+handshake_ms_;
}
void Uci::line(const std::string& s) {
    if(phase_==Phase::Uci) {
        if(s.rfind("id name ",0)==0) identity=s.substr(8,256);
        else if(s.rfind("option name ",0)==0) {
            auto t=s.find(" type ",12);
            if(t==std::string::npos || options_.size()>=256) throw std::runtime_error("Неверные параметры UCI");
            auto name=s.substr(12,t-12); std::istringstream in(s.substr(t+6));Option o;in>>o.type;
            std::string token;
            while(in>>token) {
                if(token=="min") {if(!(in>>o.min)) throw std::runtime_error("Неверный диапазон UCI");}
                if(token=="max") {if(!(in>>o.max)) throw std::runtime_error("Неверный диапазон UCI");}
            }
            if(o.min < -1000000000 || o.max<o.min || o.max>1000000000) throw std::runtime_error("Неверный диапазон UCI");
            o.choices=" "+s.substr(t+6)+" ";options_[name]=o;
        } else if(s=="uciok") configure();
    } else if(phase_==Phase::ReadyWait && s=="readyok") phase_=Phase::Ready;
    else if(analysis_ && phase_==Phase::Search && s.rfind("info ",0)==0) {
        if(auto e=parse_info(s,position_.white())) {
            auto b=position_;bool legal=true;
            for(auto& u:e->pv) if(!b.play_uci(u)) {legal=false;break;}
            if(legal) {
                auto it=analysis_lines_.find(e->pv.front());
                if(it==analysis_lines_.end() || e->depth>=it->second.depth) analysis_lines_[e->pv.front()]=*e;
            }
        }
    } else if(s.rfind("bestmove ",0)==0) {
        if(phase_!=Phase::Search) throw std::runtime_error("Неожиданный ответ движка");
        std::istringstream in(s.substr(9));std::string u;in>>u;
        if(u=="0000" || u=="(none)") {
            if(position_.legal().empty()) {phase_=Phase::Ready;return;}
            throw std::runtime_error("Движок не вернул ход");
        }
        if(!position_.find(u)) throw std::runtime_error("Движок вернул недопустимый ход");
        if(analysis_) {auto it=analysis_lines_.find(u);if(it!=analysis_lines_.end()) evaluation_=it->second;}
        if(analysis_ && !evaluation_) throw std::runtime_error("Движок не вернул точную оценку");
        if(analysis_ && evaluation_->pv.front()!=u) throw std::runtime_error("Оценка не совпадает с ответом движка");
        result_=EngineReply{generation_,u,evaluation_};phase_=Phase::Ready;
    }
}
void Uci::search(const Session& s,unsigned gen) {
    if(analysis_ || !ready() || gen!=generation_ || s.mode!="bot" || s.terminal!="playing") throw std::runtime_error("Поиск недоступен");
    position_=s.replay(); if(!position_.outcome().empty()) return;
    auto limits=think_limit(settings_.level);
    std::string command="position fen "+s.start_fen+" moves";
    for(auto& m:s.moves) command+=" "+m;
    send(command);
    send("go movetime "+std::to_string(limits.milliseconds)+" depth "+std::to_string(limits.depth)+" nodes "+std::to_string(limits.nodes));
    phase_=Phase::Search;deadline_=monotonic_ms()+limits.milliseconds+handshake_ms_;
}
void Uci::analyse(const Session& s,size_t ply,unsigned gen) {
    if(!analysis_ || !ready() || gen!=generation_ || !s.completed() || ply>s.moves.size())
        throw std::runtime_error("Разбор недоступен");
    Session prefix=s;prefix.mode="local";prefix.terminal="playing";
    prefix.server_status.clear();prefix.server_winner.clear();prefix.moves.resize(ply);
    position_=prefix.replay();
    if(!position_.outcome().empty()) throw std::runtime_error("Конечная позиция");
    evaluation_.reset();result_.reset();analysis_lines_.clear();
    std::string command="position fen "+s.start_fen+" moves";
    for(auto& m:prefix.moves) command+=" "+m;
    send(command);send("go movetime "+std::to_string(review_ms)+" depth "+std::to_string(review_depth)+" nodes "+std::to_string(review_nodes));
    phase_=Phase::Search;deadline_=monotonic_ms()+review_ms+handshake_ms_;
}
void Uci::tick() {
    for(auto it=retiring_.begin();it!=retiring_.end();) {
        auto r=waitpid(*it,nullptr,WNOHANG);
        if(r==*it || (r<0 && errno==ECHILD)) it=retiring_.erase(it);
        else {kill(*it,SIGKILL);++it;}
    }
    if(!active()) return;
    try {
        if(!pending_.empty()) {
            auto n=::send(input_,pending_.data(),pending_.size(),MSG_NOSIGNAL|MSG_DONTWAIT);
            if(n>0) pending_.erase(0,n); else if(n<0 && errno!=EAGAIN && errno!=EWOULDBLOCK && errno!=EINTR) throw std::runtime_error("Движок закрыл вход");
        }
        char buf[4096];
        // Drain stderr without displaying arbitrary engine text or blocking on floods.
        for(int i=0;i<16;i++) {auto n=read(stderr_,buf,sizeof(buf));if(n<=0) break;}
        for(int i=0;i<16;i++) {
            auto n=read(output_,buf,sizeof(buf));
            if(n==0) throw std::runtime_error("Движок завершился");
            if(n<0) {if(errno==EAGAIN || errno==EWOULDBLOCK || errno==EINTR) break;throw std::runtime_error("Ошибка чтения движка");}
            buffer_.append(buf,n);
            size_t end;
            while((end=buffer_.find('\n'))!=std::string::npos) {if(end>32768) throw std::runtime_error("Слишком длинный ответ UCI");auto s=buffer_.substr(0,end);buffer_.erase(0,end+1);if(!s.empty() && s.back()=='\r') s.pop_back();line(s);}
            if(buffer_.size()>32768) throw std::runtime_error("Слишком длинный ответ UCI");
        }
        if(phase_!=Phase::Ready && monotonic_ms()>deadline_) throw std::runtime_error("Движок не ответил вовремя");
    } catch(const std::exception& e) {fail(e.what());}
}
} // namespace machess
