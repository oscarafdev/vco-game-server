#pragma once
#include "vco/common.hpp"
namespace vco::game {
struct Player;
// Transient state of a live scene transfer; character ownership remains in durable storage.
Json capture_player_transfer(const Player &player);
void restore_player_transfer(Player &player, const Json &snapshot);
} // namespace vco::game
