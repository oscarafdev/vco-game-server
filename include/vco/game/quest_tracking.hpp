#pragma once
#include "vco/common.hpp"

namespace vco::game {
struct Player;
bool handle_quest_tracking_command(Player &player, const std::vector<std::string> &words);
void send_quest_tracking(Player &player);
} // namespace vco::game
