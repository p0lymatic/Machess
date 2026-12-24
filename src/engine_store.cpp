#include "engine_store.hpp"
#include "version.hpp"
#include <curl/curl.h>
#include <glib.h>
#include <glib/gstdio.h>
#include <atomic>
#include <cctype>
#include <utility>
#include <json-glib/json-glib.h>
#include <algorithm>
#include <array>
#include <cerrno>
#include <cstdlib>
#include <dirent.h>
#include <fcntl.h>
#include <map>
#include <set>
#include <stdexcept>
#include <sys/stat.h>
#include <unistd.h>
namespace machess {
namespace {
constexpr size_t engine_limit=16*1024*1024, manifest_limit=256*1024;
const std::string release_base="https://github.com/p0lymatic/Machess/releases/download/engines/";
void need(bool yes,const char* why="Некорректные данные движка"){if(!yes)throw std::runtime_error(why);}
bool clean_url(const std::string& u){return u.size()<8192&&std::all_of(u.begin(),u.end(),[](unsigned char c){return c>32&&c<127&&c!='\\';});}
bool valid_version(const std::string& v){
    int dots=0;bool digit=false;
    for(char c:v){
        if(c>='0'&&c<='9'){digit=true;continue;}
        if(c=='.'&&digit&&dots<2){++dots;digit=false;continue;}
        return false;
    }
    return digit&&dots>=1;
}
bool valid_sha256(const std::string& s){
    if(s.size()!=64)return false;
    return std::all_of(s.begin(),s.end(),[](char c){return (c>='0'&&c<='9')||(c>='a'&&c<='f');});
}
bool valid_endpoint(const std::string& s){
    const std::string prefix="http://127.0.0.1:";
    if(s.rfind(prefix,0)!=0)return false;
    auto port=s.substr(prefix.size());
    return !port.empty()&&port.size()<=5&&std::all_of(port.begin(),port.end(),[](char c){return c>='0'&&c<='9';});
}
std::string asset_arch(const std::string& a){
    if(a=="armhf"||a=="armv7")return "armv7";
    if(a=="amd64")return "amd64";
    return {};
}
std::vector<std::string> version_parts(const std::string& v){
    std::vector<std::string> parts;std::string cur;
    for(char c:v){if(c=='.'){parts.push_back(cur);cur.clear();}else cur.push_back(c);}
    parts.push_back(cur);
    for(auto& p:parts){auto n=p.find_first_not_of('0');p=n==std::string::npos?"0":p.substr(n);}
    return parts;
}
int compare_versions(const std::string& a,const std::string& b){
    auto x=version_parts(a),y=version_parts(b);
    while(x.size()<3)x.push_back("0");
    while(y.size()<3)y.push_back("0");
    for(size_t i=0;i<3;++i){
        if(x[i].size()!=y[i].size())return x[i].size()<y[i].size()?-1:1;
        if(x[i]!=y[i])return x[i]<y[i]?-1:1;
    }
    return 0;
}
bool newer_asset(const EngineAsset& a,const EngineAsset& b){
    int c=compare_versions(a.version,b.version);
    return c!=0?c>0:a.version>b.version;
}
bool redirect_url(const std::string& url){
    if(!clean_url(url))return false;
    // GitHub's signed release CDN. No suffix matching, credentials, ports or HTTP downgrade.
    for(auto host:{"https://release-assets.githubusercontent.com/","https://objects.githubusercontent.com/"}){
        std::string prefix(host);
        if(url.rfind(prefix,0)!=0)continue;
        if(url.find('@',prefix.size())!=std::string::npos)return false;
        auto end=url.find_first_of("?#");
        std::string path=url.substr(prefix.size()-1,end==std::string::npos?std::string::npos:end-(prefix.size()-1));
        size_t begin=0;
        while(begin<=path.size()){
            auto slash=path.find('/',begin);
            auto segment=path.substr(begin,slash==std::string::npos?std::string::npos:slash-begin);
            if(segment=="..")return false;
            if(slash==std::string::npos)break;
            begin=slash+1;
        }
        return true;
    }
    return false;
}
struct Json {
    JsonParser* p=json_parser_new();
    std::map<JsonObject*,std::set<std::string>> keys;
    bool duplicate=false;
    explicit Json(const std::string& text) {
        g_signal_connect(p,"object-member",G_CALLBACK(+[](JsonParser*,JsonObject* o,const gchar* key,gpointer data){auto& j=*static_cast<Json*>(data);if(!j.keys[o].insert(key).second)j.duplicate=true;}),this);
        if(!json_parser_load_from_data(p,text.data(),text.size(),nullptr)||duplicate){g_object_unref(p);p=nullptr;throw std::runtime_error("Некорректный JSON манифеста движка");}
    }
    ~Json(){if(p)g_object_unref(p);}
    JsonObject* object() {auto n=json_parser_get_root(p);need(n&&JSON_NODE_HOLDS_OBJECT(n));return json_node_get_object(n);}
};
JsonNode* member(JsonObject* o,const char* k,GType type) {auto n=json_object_get_member(o,k);need(n&&json_node_get_value_type(n)==type);return n;}
std::string str(JsonObject* o,const char* k){return json_node_get_string(member(o,k,G_TYPE_STRING));}
int64_t integer(JsonObject* o,const char* k){return json_node_get_int(member(o,k,G_TYPE_INT64));}
JsonArray* array(JsonObject* o,const char* k){auto n=json_object_get_member(o,k);need(n&&JSON_NODE_HOLDS_ARRAY(n));return json_node_get_array(n);}
JsonObject* object_at(JsonArray* a,unsigned i){auto n=json_array_get_element(a,i);need(n&&JSON_NODE_HOLDS_OBJECT(n));return json_node_get_object(n);}
std::vector<EngineAsset> parse_manifest(const std::string& body,const std::string& wanted_arch,const std::string& endpoint){
    Json doc(body);
    auto root=doc.object();
    need(integer(root,"schema")==1,"Неподдерживаемая схема манифеста движка");
    auto entries=array(root,"assets");
    auto n=json_array_get_length(entries);
    need(n>0&&n<=256,"Некорректный список движков");
    std::set<std::pair<std::string,std::string>> seen;
    std::vector<EngineAsset> result;
    for(unsigned i=0;i<n;++i){
        auto item=object_at(entries,i);
        auto version=str(item,"version"),arch=str(item,"architecture"),name=str(item,"name");
        auto url=str(item,"url"),sha=str(item,"sha256");
        auto size=integer(item,"size");
        need(valid_version(version),"Недопустимая версия движка");
        need(arch=="armv7"||arch=="amd64","Недопустимая архитектура движка");
        need(name=="stockfish-"+version+"-"+arch,"Недопустимое имя движка");
        need(clean_url(url),"Недопустимый адрес движка");
        if(endpoint.empty())need(url==release_base+name,"Недопустимый адрес движка");
        else need(url==endpoint+"/asset/"+name,"Недопустимый адрес движка");
        need(valid_sha256(sha),"Недопустимый SHA256 движка");
        need(size>0&&size<=int64_t(engine_limit),"Недопустимый размер движка");
        need(seen.emplace(version,arch).second,"Дубликат движка в манифесте");
        if(arch==wanted_arch)result.push_back(EngineAsset{version,arch,name,url,sha,size_t(size)});
    }
    std::sort(result.begin(),result.end(),newer_asset);
    return result;
}
int private_directory(const std::string& path) {
    need(!path.empty() && path[0]=='/',"Нужен абсолютный каталог движков");
    int parent=open("/",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    need(parent>=0,"Не удалось открыть каталог данных");
    try {
        size_t begin=1;
        while(begin<path.size()) {
            auto end=path.find('/',begin);
            std::string component=path.substr(begin,end==std::string::npos?end:end-begin);
            need(!component.empty() && component!="." && component!="..","Небезопасный путь к движкам");
            int child=openat(parent,component.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
            if(child<0 && errno==ENOENT) {
                need(mkdirat(parent,component.c_str(),0700)==0,"Не удалось создать каталог движков");
                child=openat(parent,component.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
            }
            need(child>=0,"Небезопасный каталог движков");
            struct stat st{};
            bool last=end==std::string::npos;
            bool ok=fstat(child,&st)==0 && (st.st_uid==getuid() || st.st_uid==0);
            if(last) ok=ok && st.st_uid==getuid() && (st.st_mode&0777)==0700;
            else ok=ok && ((st.st_mode&0022)==0 || (st.st_uid==0 && (st.st_mode&S_ISVTX)));
            if(!ok){close(child);throw std::runtime_error("Небезопасные права каталога движков");}
            close(parent);parent=child;
            if(last)return parent;
            begin=end+1;
        }
        throw std::runtime_error("Небезопасный путь к движкам");
    }catch(...){close(parent);throw;}
}
std::string read_private(int dir,const std::string& name,size_t limit) {
    int fd=openat(dir,name.c_str(),O_RDONLY|O_NOFOLLOW|O_CLOEXEC);need(fd>=0,"Не удалось прочитать файл движка");
    struct stat st{};if(fstat(fd,&st)!=0||!S_ISREG(st.st_mode)||st.st_uid!=getuid()||(st.st_mode&0777)!=0600||st.st_size<0||size_t(st.st_size)>limit){close(fd);throw std::runtime_error("Небезопасный файл движка");}
    std::string bytes;char buf[16384];ssize_t n;while((n=read(fd,buf,sizeof buf))>0){bytes.append(buf,n);if(bytes.size()>limit){close(fd);throw std::runtime_error("Превышен размер файла движка");}}close(fd);need(n==0);return bytes;
}
bool write_all(int fd,const char* data,size_t size){
    size_t offset=0;
    while(offset<size){
        auto n=write(fd,data+offset,size-offset);
        if(n<0&&errno==EINTR)continue;
        if(n<=0)return false;
        offset+=size_t(n);
    }
    return true;
}
std::string digest(const std::string& bytes){auto s=g_compute_checksum_for_data(G_CHECKSUM_SHA256,reinterpret_cast<const guchar*>(bytes.data()),bytes.size());std::string result=s;g_free(s);return result;}
}
struct EngineStore::Work {
    std::atomic<bool> cancelled{false},finished{false};
    std::atomic<size_t> received{0},total{0};
    EngineStoreState state=EngineStoreState::Error;
    std::string message;
    std::vector<EngineAsset> versions;
    bool has_versions=false;
    struct HttpResult {long status=0;std::string body,location;};
    struct Transfer {Work* work;HttpResult* response;size_t limit;};
    static size_t write(char* data,size_t a,size_t b,void* ptr){
        auto& t=*static_cast<Transfer*>(ptr);size_t n=a*b;
        if(t.work->cancelled||n>t.limit-t.response->body.size())return 0;
        try{t.response->body.append(data,n);t.work->received=t.response->body.size();return n;}catch(...){return 0;}
    }
    static size_t header(char* data,size_t a,size_t b,void* ptr){
        auto& r=*static_cast<HttpResult*>(ptr);size_t n=a*b;std::string h(data,n);
        if(h.rfind("HTTP/",0)==0)r.location.clear();
        std::transform(h.begin(),h.end(),h.begin(),[](unsigned char c){return std::tolower(c);});
        if(h.rfind("location:",0)==0){
            r.location=std::string(data+9,n-9);
            while(!r.location.empty()&&(r.location.back()=='\r'||r.location.back()=='\n'||r.location.back()==' '))r.location.pop_back();
            while(!r.location.empty()&&r.location[0]==' ')r.location.erase(0,1);
        }
        return n;
    }
    HttpResult get(std::string url,size_t limit,bool fixture){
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
            need(!cancelled,"Отменено");
            if(rc==CURLE_WRITE_ERROR)throw std::runtime_error("Превышен размер ответа");
            need(rc==CURLE_OK,"Не удалось загрузить: сеть или TLS");
            if(response.status==301||response.status==302||response.status==303||response.status==307||response.status==308){
                need(redirects<3&&redirect_url(response.location),"Небезопасное перенаправление");
                url=response.location;fixture=false;continue;
            }
            return response;
        }
        throw std::runtime_error("Слишком много перенаправлений");
    }
};
EngineStore::EngineStore(std::string directory,std::string architecture,std::string fixture)
 :directory_(std::move(directory)),arch_(asset_arch(architecture)),endpoint_(std::move(fixture)) {
    if(!endpoint_.empty())need(valid_endpoint(endpoint_),"Недопустимый тестовый адрес");
    static const auto init=curl_global_init(CURL_GLOBAL_DEFAULT);need(init==CURLE_OK);
    if(directory_.empty()){
        const char* base=g_get_user_data_dir();
        need(base&&base[0],"Каталог данных недоступен");
        directory_=std::string(base)+"/machess/engines";
    }
    directory_fd_=private_directory(directory_);
    try{load_selection();}catch(...){close(directory_fd_);directory_fd_=-1;throw;}
}
EngineStore::~EngineStore(){if(work_)work_->cancelled=true;if(worker_.joinable())worker_.join();if(directory_fd_>=0)close(directory_fd_);}
void EngineStore::load_selection(){
    selected_.clear();
    try{
        struct stat st{};
        if(fstatat(directory_fd_,"engines.ini",&st,AT_SYMLINK_NOFOLLOW)!=0)return;
        auto bytes=read_private(directory_fd_,"engines.ini",4096);
        auto k=g_key_file_new();
        if(g_key_file_load_from_data(k,bytes.data(),bytes.size(),G_KEY_FILE_NONE,nullptr)){
            gchar* v=g_key_file_get_string(k,"engine","version",nullptr);
            if(v){std::string version=v;if(valid_version(version)&&installed_version(version))selected_=version;}
            g_free(v);
        }
        g_key_file_unref(k);
    }catch(...){selected_.clear();}
}
void EngineStore::save_selection(const std::string& version,const std::string& path){
    auto k=g_key_file_new();
    g_key_file_set_string(k,"engine","version",version.c_str());
    g_key_file_set_string(k,"engine","path",path.c_str());
    gsize len=0;gchar* data=g_key_file_to_data(k,&len,nullptr);
    std::string bytes(data?data:"",len);g_free(data);g_key_file_unref(k);
    gchar* uuid=g_uuid_string_random();
    std::string temp=std::string("engines-")+uuid+"-"+std::to_string(getpid())+".tmp";g_free(uuid);
    int fd=openat(directory_fd_,temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0600);
    need(fd>=0,"Не удалось сохранить выбор движка");
    bool ok=write_all(fd,bytes.data(),bytes.size())&&fsync(fd)==0;close(fd);
    struct stat st{};
    if(fstatat(directory_fd_,"engines.ini",&st,AT_SYMLINK_NOFOLLOW)==0)ok=ok&&S_ISREG(st.st_mode)&&st.st_uid==getuid()&&(st.st_mode&0777)==0600;
    if(!ok||renameat(directory_fd_,temp.c_str(),directory_fd_,"engines.ini")!=0){unlinkat(directory_fd_,temp.c_str(),0);throw std::runtime_error("Не удалось сохранить выбор движка");}
    fsync(directory_fd_);
}
bool EngineStore::installed_version(const std::string& version) const{
    if(!valid_version(version))return false;
    std::string sub="stockfish-"+version;
    int fd=openat(directory_fd_,sub.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
    if(fd<0)return false;
    struct stat st{};
    bool ok=fstatat(fd,"stockfish",&st,AT_SYMLINK_NOFOLLOW)==0&&S_ISREG(st.st_mode);
    close(fd);
    return ok;
}
std::string EngineStore::executable_for(const std::string& directory,const std::string& version){
    if(directory.empty()||!valid_version(version))return {};
    return directory+(directory.back()=='/'?"":"/")+"stockfish-"+version+"/stockfish";
}
std::vector<std::string> EngineStore::installed() const{
    std::vector<std::string> result;
    int fd=openat(directory_fd_,".",O_RDONLY|O_DIRECTORY|O_CLOEXEC);
    if(fd>=0){
        DIR* d=fdopendir(fd);
        if(d){
            while(auto* e=readdir(d)){
                std::string name=e->d_name;
                if(name.rfind("stockfish-",0)!=0)continue;
                auto version=name.substr(10);
                if(valid_version(version)&&installed_version(version))result.push_back(version);
            }
            closedir(d);
        }else close(fd);
    }
    std::sort(result.begin(),result.end(),[](const std::string& a,const std::string& b){
        int c=compare_versions(a,b);
        return c!=0?c>0:a>b;
    });
    return result;
}
bool EngineStore::select(const std::string& version){
    if(!valid_version(version)||!installed_version(version))return false;
    auto path=executable_for(directory_,version);
    try{save_selection(version,path);}catch(...){return false;}
    selected_=version;
    return true;
}
std::string EngineStore::selected() const{
    if(selected_.empty()||!installed_version(selected_))return {};
    return selected_;
}
std::string EngineStore::executable() const{
    auto version=selected();
    return version.empty()?std::string():executable_for(directory_,version);
}
std::string EngineStore::installed_executable(const std::string& version) const{
    if(!valid_version(version)||!installed_version(version))return {};
    return executable_for(directory_,version);
}
void EngineStore::check(){
    if(busy())return;
    versions_.clear();
    if(arch_.empty()){state_=EngineStoreState::Error;message_="Архитектура не поддерживается";return;}
    launch(false,{});
}
bool EngineStore::download(const std::string& version){
    if(busy())return false;
    auto found=std::find_if(versions_.begin(),versions_.end(),[&](const EngineAsset& a){return a.version==version;});
    if(found==versions_.end()){state_=EngineStoreState::Error;message_="Версия движка не найдена";return false;}
    launch(true,*found);
    return true;
}
void EngineStore::cancel(){if(work_)work_->cancelled=true;state_=EngineStoreState::Cancelled;message_.clear();}
void EngineStore::launch(bool downloading,const EngineAsset& asset){
    state_=downloading?EngineStoreState::Downloading:EngineStoreState::Checking;
    message_.clear();work_=std::make_unique<Work>();
    auto* w=work_.get();auto arch=arch_,endpoint=endpoint_;int dirfd=directory_fd_;
    worker_=std::thread([w,downloading,arch,endpoint,dirfd,asset]{
        std::string temp;int vdir=-1;
        try{
            if(!downloading){
                auto manifest_url=endpoint.empty()?release_base+"stockfish-manifest.json":endpoint+"/manifest";
                auto r=w->get(manifest_url,manifest_limit,!endpoint.empty());
                need(r.status==200,"Не удалось загрузить манифест движка");
                auto assets=parse_manifest(r.body,arch,endpoint);
                w->versions=std::move(assets);
                w->has_versions=true;
                w->state=EngineStoreState::Ready;
                w->message=w->versions.empty()?"Нет версий для этой архитектуры":"Доступно версий: "+std::to_string(w->versions.size());
            }else{
                w->total=asset.size;
                auto r=w->get(asset.url,asset.size,!endpoint.empty());
                need(r.status==200,"Не удалось загрузить движок");
                need(r.body.size()==asset.size,"Размер движка не совпадает");
                need(digest(r.body)==asset.sha256,"Хеш движка не совпадает");
                need(!w->cancelled,"Отменено");
                std::string dirname="stockfish-"+asset.version;
                vdir=openat(dirfd,dirname.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
                if(vdir<0&&errno==ENOENT){
                    need(mkdirat(dirfd,dirname.c_str(),0700)==0,"Не удалось создать каталог движка");
                    vdir=openat(dirfd,dirname.c_str(),O_RDONLY|O_DIRECTORY|O_NOFOLLOW|O_CLOEXEC);
                }
                need(vdir>=0,"Не удалось открыть каталог движка");
                struct stat st{};
                need(fstat(vdir,&st)==0&&S_ISDIR(st.st_mode)&&st.st_uid==getuid()&&(st.st_mode&0022)==0,"Небезопасный каталог движка");
                gchar* uuid=g_uuid_string_random();
                temp=std::string("stockfish.tmp-")+uuid;g_free(uuid);
                int fd=openat(vdir,temp.c_str(),O_WRONLY|O_CREAT|O_EXCL|O_NOFOLLOW|O_CLOEXEC,0700);
                need(fd>=0,"Не удалось создать файл движка");
                bool ok=write_all(fd,r.body.data(),r.body.size())&&fsync(fd)==0&&fchmod(fd,0755)==0&&fsync(fd)==0;
                close(fd);
                need(ok,"Не удалось сохранить движок");
                need(!w->cancelled,"Отменено");
                need(renameat(vdir,temp.c_str(),vdir,"stockfish")==0,"Не удалось завершить загрузку");
                fsync(vdir);fsync(dirfd);temp.clear();
                w->state=EngineStoreState::Ready;
                w->message="Движок загружен и проверен";
            }
        }catch(const std::exception& e){w->state=EngineStoreState::Error;w->message=e.what();}
        if(!temp.empty()&&vdir>=0)unlinkat(vdir,temp.c_str(),0);
        if(vdir>=0)close(vdir);
        if(w->cancelled){w->state=EngineStoreState::Cancelled;w->message.clear();}
        w->finished=true;
    });
}
void EngineStore::tick(){
    if(!work_||!work_->finished)return;
    if(worker_.joinable())worker_.join();
    if(work_->cancelled){state_=EngineStoreState::Cancelled;message_.clear();}
    else{
        state_=work_->state;message_=work_->message;
        if(work_->has_versions)versions_=std::move(work_->versions);
    }
    work_.reset();
}
double EngineStore::progress() const{
    if(!work_||!work_->total)return 0.;
    return std::min(1.,double(work_->received)/double(work_->total));
}
std::string EngineStore::message() const{
    switch(state_){
        case EngineStoreState::Idle:return message_.empty()?"Движок не выбран":message_;
        case EngineStoreState::Checking:return "Проверка версий…";
        case EngineStoreState::Downloading:return "Загрузка…";
        case EngineStoreState::Ready:return message_.empty()?"Готово":message_;
        case EngineStoreState::Cancelled:return "Отменено";
        case EngineStoreState::Error:return message_.empty()?"Ошибка загрузки движка":message_;
    }
    return {};
}
}
