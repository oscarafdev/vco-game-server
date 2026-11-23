#pragma once
#include "vco/common.hpp"
namespace vco::game {
struct Player;
void report_client_gap(Player &player, const std::string &kind, const std::string &code,
                       const std::string &reason, Json detail = Json::object()) noexcept;
} // namespace vco::game
