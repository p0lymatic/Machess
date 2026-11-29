// Explicit, bounded unauthenticated public-GitHub observation; not part of offline tests.
#include "updater.hpp"
#include "version.hpp"
#include <glib.h>
#include <iostream>
int main(){
    gchar* dir=g_dir_make_tmp("machess-public-release-XXXXXX",nullptr);
    if(!dir)return 1;
    try{
        machess::Updater u(dir,MACHESS_PLATFORM,MACHESS_ARCH);g_free(dir);u.check();
        auto end=g_get_monotonic_time()+20000000;
        while(u.busy()&&g_get_monotonic_time()<end){u.tick();g_usleep(10000);}
        if(u.busy()){u.cancel();std::cout<<"Public GitHub observation timed out\n";return 2;}
        std::cout<<"Public GitHub (no credentials): "<<u.message()<<"\n";
        return u.state()==machess::UpdateState::Error?1:0;
    }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}
}
