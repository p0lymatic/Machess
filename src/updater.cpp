#include "updater.hpp"
#include "version.hpp"
#include <curl/curl.h>
#include <gio/gio.h>
#include <glib/gstdio.h>
#include <json-glib/json-glib.h>
#include <algorithm>
#include <array>
#include <chrono>
#include <fcntl.h>
#include <map>
#include <regex>
#include <set>
#include <stdexcept>
#include <sys/stat.h>
#include <sys/wait.h>
#include <signal.h>
#include <unistd.h>
namespace machess {
namespace {
constexpr size_t package_limit=32*1024*1024, json_limit=65536;
const std::string repo="https://github.com/p0lymatic/Machess/releases/download/";
void need(bool yes,const char* why="Некорректные данные релиза") {if(!yes)throw std::runtime_error(why);}
std::array<int,3> semver(const std::string& v) {
    static const std::regex re("(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})\\.(0|[1-9][0-9]{0,8})");
    std::smatch m;need(std::regex_match(v,m,re));return {std::stoi(m[1]),std::stoi(m[2]),std::stoi(m[3])};
}
bool target(const std::string& p,const std::string& a) {return (p=="leste"&&(a=="armhf"||a=="amd64"))||(p=="desktop"&&a=="amd64");}
bool safe_name(const std::string& n) {return n.size()<=128&&std::regex_match(n,std::regex("[A-Za-z0-9][A-Za-z0-9_.-]*"))&&n.find("..") == std::string::npos;}
bool clean_url(const std::string& u) {return u.size()<8192&&std::all_of(u.begin(),u.end(),[](unsigned char c){return c>32&&c<127&&c!='\\';});}
struct Json {
    JsonParser* p=json_parser_new();
    std::map<JsonObject*,std::set<std::string>> keys;
    bool duplicate=false;
    explicit Json(const std::string& text) {
        g_signal_connect(p,"object-member",G_CALLBACK(+[](JsonParser*,JsonObject* o,const gchar* key,gpointer data){auto& j=*static_cast<Json*>(data);if(!j.keys[o].insert(key).second)j.duplicate=true;}),this);
        if(!json_parser_load_from_data(p,text.data(),text.size(),nullptr)||duplicate){g_object_unref(p);p=nullptr;throw std::runtime_error("Некорректный JSON релиза");}
    }
    ~Json(){if(p)g_object_unref(p);}
    JsonObject* object() {auto n=json_parser_get_root(p);need(n&&JSON_NODE_HOLDS_OBJECT(n));return json_node_get_object(n);}
};
JsonNode* member(JsonObject* o,const char* k,GType type) {auto n=json_object_get_member(o,k);need(n&&json_node_get_value_type(n)==type);return n;}
std::string str(JsonObject* o,const char* k){return json_node_get_string(member(o,k,G_TYPE_STRING));}
int64_t number(JsonObject* o,const char* k){return json_node_get_int(member(o,k,G_TYPE_INT64));}
bool boolean(JsonObject* o,const char* k){return json_node_get_boolean(member(o,k,G_TYPE_BOOLEAN));}
JsonArray* array(JsonObject* o,const char* k){auto n=json_object_get_member(o,k);need(n&&JSON_NODE_HOLDS_ARRAY(n));return json_node_get_array(n);}
JsonObject* object_at(JsonArray* a,unsigned i){auto n=json_array_get_element(a,i);need(n&&JSON_NODE_HOLDS_OBJECT(n));return json_node_get_object(n);}
int private_directory(const std::string& path) {
    need(!path.empty() && path[0]=='/',"Нужен абсолютный каталог обновлений");
    int parent=open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    need(parent>=0,"Не удалось открыть кэш");
    try {
        size_t begin=1;
        while(begin<path.size()) {
            auto end=path.find('/',begin);
            std::string component=path.substr(begin,end==std::string::npos?end:end-begin);
            need(!component.empty() && component!="." && component!="..","Небезопасный путь кэша");
            int child=openat(parent,component.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
            if(child<0 && errno==ENOENT) {
                need(mkdirat(parent,component.c_str(),0700)==0,"Не удалось создать кэш");
                child=openat(parent,component.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
            }
            need(child>=0,"Небезопасный каталог кэша");
            struct stat st{};
            bool last=end==std::string::npos;
            bool ok=fstat(child,&st)==0 && (st.st_uid==getuid() || st.st_uid==0);
            if(last) ok=ok && st.st_uid==getuid() && (st.st_mode&0777)==0700;
            else ok=ok && ((st.st_mode&0022)==0 || (st.st_uid==0 && (st.st_mode&S_ISVTX)));
            if(!ok){close(child);throw std::runtime_error("Небезопасные права каталога кэша");}
            close(parent);parent=child;
            if(last)return parent;
            begin=end+1;
        }
        throw std::runtime_error("Небезопасный путь кэша");
    }catch(...){close(parent);throw;}
}
std::string read_private(int dir,const std::string& name,size_t limit) {
    int fd=openat(dir,name.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC);need(fd>=0,"Не удалось прочитать пакет");
    struct stat st{};if(fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&0777)!=0600||st.st_size<0||size_t(st.st_size)>limit){close(fd);throw std::runtime_error("Небезопасный файл кэша");}
    std::string bytes;char buf[16384];ssize_t n;while((n=read(fd,buf,sizeof buf))>0){bytes.append(buf,n);if(bytes.size()>limit){close(fd);throw std::runtime_error("Превышен размер пакета");}}close(fd);need(n==0);return bytes;
}
std::string digest(const std::string& bytes){auto s=g_compute_checksum_for_data(G_CHECKSUM_SHA256,reinterpret_cast<const guchar*>(bytes.data()),bytes.size());std::string result=s;g_free(s);return result;}
void package_metadata(const std::string& path,const UpdateOffer& offer,const std::string& platform,const std::string& arch,const std::atomic<bool>& cancelled) {
    const char* fields[]={"Package","Version","Architecture","X-Machess-Platform"};
    const std::string expected[]={"machess",offer.version,arch,platform};
    // dpkg-deb reads metadata, never installs or executes maintainer scripts. Fixed argv, no shell.
    for(int i=0;i<4;++i){
        const gchar* args[]={"/usr/bin/dpkg-deb","--field",path.c_str(),fields[i],nullptr};
        GPid pid=0;int pipe=-1;
        need(g_spawn_async_with_pipes(nullptr,const_cast<gchar**>(args),nullptr,
             GSpawnFlags(G_SPAWN_DO_NOT_REAP_CHILD|G_SPAWN_STDERR_TO_DEV_NULL),nullptr,nullptr,&pid,nullptr,&pipe,nullptr,nullptr),"Не удалось прочитать метаданные");
        fcntl(pipe,F_SETFL,O_NONBLOCK);std::string value;bool reaped=false,ok=true;int status=0;
        auto deadline=g_get_monotonic_time()+3000000;
        while(!reaped){
            char b[512];ssize_t n;while((n=read(pipe,b,sizeof b))>0){value.append(b,n);if(value.size()>4096){ok=false;break;}}
            reaped=waitpid(pid,&status,WNOHANG)==pid;
            if(cancelled||!ok||g_get_monotonic_time()>deadline){ok=false;if(!reaped){kill(pid,SIGKILL);waitpid(pid,&status,0);reaped=true;}break;}
            if(!reaped)g_usleep(1000);
        }
        char b[512];ssize_t n;while(ok&&(n=read(pipe,b,sizeof b))>0){value.append(b,n);if(value.size()>4096)ok=false;}
        close(pipe);g_spawn_close_pid(pid);
        if(!value.empty()&&value.back()=='\n')value.pop_back();
        need(ok&&WIFEXITED(status)&&WEXITSTATUS(status)==0&&value==expected[i],"Метаданные пакета не совпадают");
    }
}
}
bool update_newer(const std::string& a,const std::string& b){return semver(a)>semver(b);}
bool update_asset_url(const std::string& url,const std::string& v,const std::string& name){try{semver(v);return clean_url(url)&&safe_name(name)&&url==repo+"v"+v+"/"+name;}catch(...){return false;}}
bool update_redirect_url(const std::string& url){
    if(!clean_url(url))return false;
    // GitHub's signed release CDN. No suffix matching, credentials, ports or HTTP downgrade.
    for(auto host:{"https://release-assets.githubusercontent.com/","https://objects.githubusercontent.com/"})
        if(url.rfind(host,0)==0)return url.find('@',std::string(host).size())==std::string::npos&&url.find("/../")==std::string::npos;
    return false;
}
struct Updater::Work {
    std::atomic<bool> cancelled{false},finished{false};
    std::atomic<size_t> received{0},total{0};
    UpdateState state=UpdateState::Error;
    UpdateOffer offer;
    std::string message,package;
    int retry=0;
    struct HttpResult {long status=0;std::string body,location;int retry=0;};
    struct Transfer {Work* work;HttpResult* response;size_t limit;};
    static size_t write(char* data,size_t a,size_t b,void* ptr){auto& t=*static_cast<Transfer*>(ptr);size_t n=a*b;if(t.work->cancelled||n>t.limit-t.response->body.size())return 0;try{t.response->body.append(data,n);t.work->received=t.response->body.size();return n;}catch(...){return 0;}}
    static size_t header(char* data,size_t a,size_t b,void* ptr){auto& r=*static_cast<HttpResult*>(ptr);size_t n=a*b;std::string h(data,n);if(h.rfind("HTTP/",0)==0){r.location.clear();r.retry=0;}std::transform(h.begin(),h.end(),h.begin(),[](unsigned char c){return std::tolower(c);});if(h.rfind("location:",0)==0){r.location=std::string(data+9,n-9);while(!r.location.empty()&&(r.location.back()=='\r'||r.location.back()=='\n'||r.location.back()==' '))r.location.pop_back();while(!r.location.empty()&&r.location[0]==' ')r.location.erase(0,1);}if(h.rfind("retry-after:",0)==0)r.retry=std::clamp(std::atoi(h.c_str()+12),1,86400);return n;}
    HttpResult get(std::string url,size_t limit,bool fixture=false){
        for(int redirects=0;redirects<=3;++redirects){
            need(!cancelled,"Отменено");HttpResult response;Transfer transfer{this,&response,limit};received=0;
            CURL* e=curl_easy_init();need(e,"Нет сетевого транспорта");
            curl_easy_setopt(e,CURLOPT_URL,url.c_str());curl_easy_setopt(e,CURLOPT_USERAGENT,"Machess/" MACHESS_VERSION);
#if LIBCURL_VERSION_NUM >= 0x075500
            curl_easy_setopt(e,CURLOPT_PROTOCOLS_STR,fixture?"http,https":"https");
#else
            curl_easy_setopt(e,CURLOPT_PROTOCOLS,long(fixture?CURLPROTO_HTTP|CURLPROTO_HTTPS:CURLPROTO_HTTPS));
#endif
            curl_easy_setopt(e,CURLOPT_FOLLOWLOCATION,0L);curl_easy_setopt(e,CURLOPT_SSL_VERIFYPEER,1L);curl_easy_setopt(e,CURLOPT_SSL_VERIFYHOST,2L);
            curl_easy_setopt(e,CURLOPT_CONNECTTIMEOUT_MS,5000L);curl_easy_setopt(e,CURLOPT_TIMEOUT_MS,60000L);curl_easy_setopt(e,CURLOPT_LOW_SPEED_LIMIT,128L);curl_easy_setopt(e,CURLOPT_LOW_SPEED_TIME,10L);curl_easy_setopt(e,CURLOPT_NOSIGNAL,1L);
            curl_easy_setopt(e,CURLOPT_WRITEFUNCTION,&write);curl_easy_setopt(e,CURLOPT_WRITEDATA,&transfer);curl_easy_setopt(e,CURLOPT_HEADERFUNCTION,&header);curl_easy_setopt(e,CURLOPT_HEADERDATA,&response);
            curl_easy_setopt(e,CURLOPT_NOPROGRESS,0L);curl_easy_setopt(e,CURLOPT_XFERINFOFUNCTION,+[](void* p,curl_off_t,curl_off_t,curl_off_t,curl_off_t)->int{return static_cast<Work*>(p)->cancelled?1:0;});curl_easy_setopt(e,CURLOPT_XFERINFODATA,this);
            auto rc=curl_easy_perform(e);curl_easy_getinfo(e,CURLINFO_RESPONSE_CODE,&response.status);curl_easy_cleanup(e);
            need(!cancelled,"Отменено");need(rc==CURLE_OK,"Не удалось загрузить: сеть или TLS");
            if(response.status==301||response.status==302||response.status==303||response.status==307||response.status==308){need(redirects<3&&update_redirect_url(response.location),"Небезопасное перенаправление");url=response.location;fixture=false;continue;}
            if(response.status==429||response.status==403){retry=response.retry?response.retry:3600;throw std::runtime_error("Лимит GitHub. Попробуйте позже");}
            return response;
        }
        throw std::runtime_error("Слишком много перенаправлений");
    }
};
Updater::Updater(std::string directory,std::string platform,std::string architecture,std::string fixture)
 :directory_(std::move(directory)),platform_(std::move(platform)),arch_(std::move(architecture)),endpoint_(std::move(fixture)) {
    if(!endpoint_.empty())need(std::regex_match(endpoint_,std::regex("http://127\\.0\\.0\\.1:[0-9]{1,5}(/[a-z]+)?")),"Недопустимый тестовый адрес");
    static const auto init=curl_global_init(CURL_GLOBAL_DEFAULT);need(init==CURLE_OK);
    directory_fd_=private_directory(directory_);
    struct stat st{};
    if(fstatat(directory_fd_,"preferences.ini",&st,AT_SYMLINK_NOFOLLOW)==0){
        try{auto bytes=read_private(directory_fd_,"preferences.ini",4096);auto k=g_key_file_new();if(g_key_file_load_from_data(k,bytes.data(),bytes.size(),G_KEY_FILE_NONE,nullptr)){if(g_key_file_has_key(k,"updates","automatic",nullptr))automatic_=g_key_file_get_boolean(k,"updates","automatic",nullptr);last_check_=std::max(int64_t(0),g_key_file_get_int64(k,"updates","last-check",nullptr));}g_key_file_unref(k);}catch(...){close(directory_fd_);directory_fd_=-1;throw;}
    }
}
Updater::~Updater(){if(work_)work_->cancelled=true;if(worker_.joinable())worker_.join();if(work_&&!work_->package.empty())unlink(work_->package.c_str());if(directory_fd_>=0)close(directory_fd_);}
void Updater::save_preferences(){
    auto bytes=std::string("[updates]\nautomatic=")+(automatic_?"true":"false")+"\nlast-check="+std::to_string(last_check_)+"\n";
    std::string temp="prefs-"+std::to_string(getpid());int fd=openat(directory_fd_,temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);need(fd>=0,"Не удалось сохранить настройки обновлений");
    bool ok=write(fd,bytes.data(),bytes.size())==ssize_t(bytes.size())&&fsync(fd)==0;close(fd);
    struct stat st{};if(fstatat(directory_fd_,"preferences.ini",&st,AT_SYMLINK_NOFOLLOW)==0)ok=ok&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&(st.st_mode&0777)==0600;
    if(!ok||renameat(directory_fd_,temp.c_str(),directory_fd_,"preferences.ini")!=0){unlinkat(directory_fd_,temp.c_str(),0);throw std::runtime_error("Не удалось сохранить настройки обновлений");}fsync(directory_fd_);
}
void Updater::set_automatic(bool enabled){automatic_=enabled;save_preferences();}
bool Updater::startup(int64_t now){if(!automatic_||busy()||now<0||(last_check_!=0&&(now<last_check_||now-last_check_<86400)))return false;last_check_=now;save_preferences();check();return true;}
bool Updater::busy() const{return work_!=nullptr;}
double Updater::progress() const {return work_&&work_->total?std::min(1.,double(work_->received)/double(work_->total)):0.;}
void Updater::check(){if(busy())return;if(g_get_real_time()/G_USEC_PER_SEC<retry_until_){state_=UpdateState::Error;message_="Лимит GitHub. Попробуйте позже";return;}offer_={};package_.clear();if(!target(platform_,arch_)){state_=UpdateState::Unsupported;return;}launch(false);}
void Updater::download(){if(!busy()&&state_==UpdateState::Available)launch(true);}
void Updater::cancel(){if(work_)work_->cancelled=true;state_=UpdateState::Cancelled;package_.clear();}
void Updater::launch(bool downloading){
    state_=downloading?UpdateState::Downloading:UpdateState::Checking;message_.clear();work_=std::make_unique<Work>();work_->offer=offer_;
    auto w=work_.get();auto platform=platform_,arch=arch_,endpoint=endpoint_,directory=directory_;int dirfd=directory_fd_;
    worker_=std::thread([w,downloading,platform,arch,endpoint,directory,dirfd]{
        std::string temp;
        try{
            if(!downloading){
                auto r=w->get(endpoint.empty()?"https://api.github.com/repos/p0lymatic/Machess/releases/latest":endpoint+"/latest",json_limit,!endpoint.empty());
                if(r.status==404){w->state=UpdateState::NoRelease;w->finished=true;return;}need(r.status==200,"Не удалось проверить релизы");
                Json release(r.body);auto o=release.object();auto tag=str(o,"tag_name");need(tag.size()>1&&tag[0]=='v');auto v=tag.substr(1);semver(v);
                if(boolean(o,"draft")||boolean(o,"prerelease")||!update_newer(v,MACHESS_VERSION)){w->state=UpdateState::Current;w->finished=true;return;}
                std::map<std::string,std::pair<std::string,size_t>> assets;auto a=array(o,"assets");need(json_array_get_length(a)<=32);
                for(unsigned i=0;i<json_array_get_length(a);++i){auto item=object_at(a,i);auto name=str(item,"name");auto url=str(item,"browser_download_url");auto size=number(item,"size");need(safe_name(name)&&size>0&&size<=int64_t(package_limit)&&update_asset_url(url,v,name)&&assets.emplace(name,std::make_pair(url,size_t(size))).second);}
                auto m=assets.find("machess-update.json");need(m!=assets.end()&&m->second.second<=json_limit,"Нет манифеста обновления");
                auto response=w->get(endpoint.empty()?m->second.first:endpoint+"/manifest",json_limit,!endpoint.empty());need(response.status==200&&response.body.size()==m->second.second);Json manifest(response.body);auto obj=manifest.object();need(number(obj,"schema")==1&&str(obj,"version")==v);
                std::set<std::pair<std::string,std::string>> seen;auto entries=array(obj,"assets");need(json_array_get_length(entries)>0&&json_array_get_length(entries)<=3);
                bool found=false;
                for(unsigned i=0;i<json_array_get_length(entries);++i){auto item=object_at(entries,i);auto p=str(item,"platform"),ar=str(item,"architecture"),name=str(item,"name"),sha=str(item,"sha256");auto size=number(item,"size");need(target(p,ar)&&seen.emplace(p,ar).second&&name=="machess_"+v+"_"+p+"_"+ar+".deb"&&std::regex_match(sha,std::regex("[0-9a-f]{64}"))&&size>0&&size<=int64_t(package_limit));auto asset=assets.find(name);need(asset!=assets.end()&&asset->second.second==size_t(size));if(p==platform&&ar==arch){w->offer={v,name,asset->second.first,sha,size_t(size)};found=true;}}
                w->state=found?UpdateState::Available:UpdateState::Unsupported;
            }else{
                auto& offer=w->offer;w->total=offer.size;
                auto response=w->get(endpoint.empty()?offer.url:endpoint+"/package",offer.size,!endpoint.empty());need(response.status==200&&response.body.size()==offer.size,"Размер пакета не совпадает");need(digest(response.body)==offer.sha256,"Хеш пакета не совпадает");need(!w->cancelled,"Отменено");
                gchar* uuid=g_uuid_string_random();std::string id=uuid;g_free(uuid);temp=id+".part";std::string final=id+".deb";
                int fd=openat(dirfd,temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);need(fd>=0,"Не удалось создать файл пакета");
                size_t offset=0;bool ok=true;while(offset<response.body.size()){auto n=write(fd,response.body.data()+offset,response.body.size()-offset);if(n<=0){ok=false;break;}offset+=n;}ok=ok&&fsync(fd)==0;close(fd);need(ok,"Не удалось сохранить пакет");
                package_metadata(directory+"/"+temp,offer,platform,arch,w->cancelled);need(!w->cancelled,"Отменено");
                need(linkat(dirfd,temp.c_str(),dirfd,final.c_str(),0)==0,"Не удалось завершить загрузку");unlinkat(dirfd,temp.c_str(),0);temp.clear();fsync(dirfd);w->package=directory+"/"+final;w->state=UpdateState::Ready;
            }
        }catch(const std::exception& e){w->state=UpdateState::Error;w->message=e.what();}
        if(!temp.empty())unlinkat(dirfd,temp.c_str(),0);
        if(w->cancelled){if(!w->package.empty())unlink(w->package.c_str());w->package.clear();w->state=UpdateState::Cancelled;}
        w->finished=true;
    });
}
void Updater::tick(){if(!work_||!work_->finished)return;if(worker_.joinable())worker_.join();if(work_->cancelled){if(!work_->package.empty())unlink(work_->package.c_str());state_=UpdateState::Cancelled;package_.clear();}else{state_=work_->state;message_=work_->message;offer_=work_->offer;package_=work_->package;if(work_->retry)retry_until_=g_get_real_time()/G_USEC_PER_SEC+work_->retry;}work_.reset();}
std::string Updater::message() const {
    switch(state_){case UpdateState::Idle:return "Версия " MACHESS_VERSION;case UpdateState::Checking:return "Проверка…";case UpdateState::Current:return "Обновлений нет";case UpdateState::NoRelease:return "Пока нет релизов";case UpdateState::Unsupported:return "Нет пакета для этой системы";case UpdateState::Available:return "Доступна версия "+offer_.version;case UpdateState::Downloading:return "Загрузка…";case UpdateState::Ready:return "Пакет проверен. Можно установить";case UpdateState::Cancelled:return "Отменено";case UpdateState::Error:return message_.empty()?"Не удалось проверить обновления":message_;}return {};
}
bool Updater::install(std::function<bool(const std::string&)> handler){
    if(busy()||state_!=UpdateState::Ready||package_.empty())return false;
    try{auto name=package_.substr(package_.find_last_of('/')+1);auto bytes=read_private(directory_fd_,name,package_limit);need(bytes.size()==offer_.size&&digest(bytes)==offer_.sha256,"Пакет изменён после проверки");
        if(handler){if(handler(package_))return true;message_="Нет установщика. Пакет: "+package_;state_=UpdateState::Error;return false;}
        auto app=g_app_info_get_default_for_type("application/vnd.debian.binary-package",FALSE);
        if(!app){message_="Нет установщика. Пакет: "+package_;state_=UpdateState::Error;return false;}
        auto file=g_file_new_for_path(package_.c_str());GList* files=g_list_append(nullptr,file);bool ok=g_app_info_launch(app,files,nullptr,nullptr);g_list_free(files);g_object_unref(file);g_object_unref(app);need(ok,"Не удалось открыть установщик");return true;
    }catch(const std::exception& e){message_=e.what();state_=UpdateState::Error;return false;}
}
}
