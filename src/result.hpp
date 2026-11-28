#pragma once
#include "session.hpp"
#include "protocol.hpp"
namespace machess {
struct Result {
    std::optional<bool> winner_white;
    std::string title, score, reason;
    bool mate = false;
};
std::optional<Result> result(const Session&);
std::optional<Result> result(const Session&, const Board&);
std::optional<Result> result(const Game&, std::optional<bool> own_white = {});
} // namespace machess
