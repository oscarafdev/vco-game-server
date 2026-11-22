#pragma once
#include "vco/game/player.hpp"
namespace vco::game {
using GuildFinish = std::function<void(const std::string &, std::function<void(Json)>)>;
void commit_guild_plan(const std::shared_ptr<Player> &player, const Json &result, GuildFinish finish);
} // namespace vco::game
