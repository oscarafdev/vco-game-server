#pragma once
#include <string>
#include <vector>
namespace vco::game {
struct Player;
bool handle_client_control(Player &player, const std::vector<std::string> &words);
} // namespace vco::game
