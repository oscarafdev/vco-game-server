#pragma once
#include <string>
namespace vco::game {
struct Player;
void transfer_money(Player &sender, const std::string &recipient, int amount);
} // namespace vco::game
