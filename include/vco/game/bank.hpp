#pragma once
#include <string>
#include <vector>

namespace vco::game {
struct Player;
namespace bank {
void open(Player &player);
bool command(Player &player, const std::vector<std::string> &words);
} // namespace bank
} // namespace vco::game
