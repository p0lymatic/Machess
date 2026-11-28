#include "result.hpp"
namespace machess {
namespace {
Result make(std::optional<bool> winner, const std::string& reason, bool mate, std::optional<bool> own) {
    return {winner, !winner ? "Ничья" : own ? (*winner==*own ? "Победа" : "Поражение")
                  : *winner ? "Белые победили" : "Чёрные победили",
            !winner ? "½–½" : *winner ? "1–0" : "0–1", reason, mate};
}
std::optional<Result> server(const std::string& status, const std::string& winner, std::optional<bool> own) {
    if(!confirmed_finish(status,winner)) return {};
    if(winner.empty() && (status=="unknownFinish" || status=="variantEnd"))
        return Result{{},"Партия завершена","*","Результат неизвестен",false};
    std::string reason = status=="mate" ? "Мат" : status=="resign" ? "Сдача"
        : status=="stalemate" ? "Пат" : status=="outoftime" || status=="timeout" ? "Время истекло"
        : status=="cheat" ? "Решение сервера" : status=="insufficientMaterialClaim" ? "Недостаточно материала"
        : status=="draw" ? "Ничья" : "Партия завершена";
    return make(winner.empty()?std::optional<bool>{}:winner=="white",reason,status=="mate",own);
}
}
std::optional<Result> result(const Game& g, std::optional<bool> own) {
    return g.loaded ? server(g.status,g.winner,own) : std::optional<Result>{};
}
std::optional<Result> result(const Session& s) {
    return result(s,s.mode=="online"?Board():s.replay());
}
std::optional<Result> result(const Session& s,const Board& b) {
    if(s.mode=="online") return server(s.server_status,s.server_winner,s.human_white);
    auto outcome=b.outcome();
    auto own=s.mode=="bot"?std::optional<bool>(s.human_white):std::optional<bool>{};
    if(s.terminal=="resigned") return make(s.mode=="bot"?!s.human_white:!b.white(),"Сдача",false,own);
    if(outcome=="Мат") return make(!b.white(),"Мат",true,own);
    if(!outcome.empty() || s.terminal=="draw") return make({},outcome.empty()?"Ничья":outcome,false,own);
    return {};
}
} // namespace machess
