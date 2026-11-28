#pragma once
#include "chess.hpp"
namespace machess {
// Every score is from White's perspective. Mate distance stays distinct from cp;
// white_wins also represents the sign of exact mate zero.
struct Score { bool mate=false; int value=0; bool white_wins=false; };
struct Evaluation { Score score; int depth=0; std::vector<std::string> pv; };
std::optional<Evaluation> parse_info(const std::string&, bool white_to_move);
std::optional<Evaluation> terminal_evaluation(const Board&);
std::string score_text(const Score&);
enum class Quality { Best, Good, Inaccuracy, Mistake, Blunder, Forced, Mate, Draw };
Quality classify(const Evaluation& before, const Evaluation& after, bool mover_white,
                 const std::string& played, bool forced, bool mate);
const char* quality_name(Quality);
// Fixed review budget, independent of the opponent level. First limit wins.
constexpr int review_ms=350, review_depth=16, review_nodes=150000;
} // namespace machess
