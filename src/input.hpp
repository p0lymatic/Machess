#pragma once
#include "chess.hpp"
#include <string>
namespace machess {
struct BoardCommand {
    enum Kind {Invalid, Square, Move} kind=Invalid;
    int from=-1, to=-1;
    char promotion=0;
};
// Keyboard state contains no game state and never commits a move while editing.
class BoardInput {
    bool overflow_=false;
  public:
    std::string buffer;
    int cursor=12;
    bool visible=false;
    void type(char ch);
    bool backspace();
    bool escape();
    void arrow(int dx,int dy,bool flipped);
    BoardCommand enter();
    void reset() {buffer.clear();overflow_=false;visible=false;cursor=12;}
};
struct FullscreenState {
    bool actual=false, requested=false;
    bool toggle() {requested=!actual;return requested;}
    void observe(bool state) {actual=state;requested=state;}
};
} // namespace machess
