#include "input.hpp"
#include <algorithm>
#include <cctype>
namespace machess {
void BoardInput::type(char ch) {
    if(buffer.size()<8)buffer+=char(std::tolower(static_cast<unsigned char>(ch)));
    else overflow_=true;
}
bool BoardInput::backspace() {
    if(overflow_){overflow_=false;return true;}
    if(buffer.empty())return false;
    buffer.pop_back();return true;
}
bool BoardInput::escape() {
    bool had=!buffer.empty() || overflow_;buffer.clear();overflow_=false;return had;
}
void BoardInput::arrow(int dx,int dy,bool flipped) {
    escape();
    int file=std::clamp(cursor%8+(flipped?-dx:dx),0,7);
    int rank=std::clamp(cursor/8+(flipped?dy:-dy),0,7);
    cursor=rank*8+file;visible=true;
}
BoardCommand BoardInput::enter() {
    auto s=buffer;bool overflow=overflow_;escape();
    if(overflow)return {};
    if(s.empty()){visible=true;return {BoardCommand::Square,-1,cursor,0};}
    auto sq=[](const std::string& v){return v.size()==2 && v[0]>='a' && v[0]<='h' && v[1]>='1' && v[1]<='8'?square(v):-1;};
    if(s.size()==2 && sq(s)>=0) {cursor=sq(s);visible=true;return {BoardCommand::Square,-1,cursor,0};}
    if(s.size()!=4 && s.size()!=5)return {};
    int from=sq(s.substr(0,2)),to=sq(s.substr(2,2));
    if(from<0 || to<0)return {};
    char promotion=s.size()==5?s[4]:0;
    if(promotion && (std::string("qrbn").find(promotion)==std::string::npos ||
        !((from/8==6 && to/8==7)||(from/8==1 && to/8==0))))return {};
    cursor=to;visible=true;return {BoardCommand::Move,from,to,promotion};
}
} // namespace machess
