#pragma once
#include "vco/common.hpp"
#include <optional>

namespace vco::game {
struct Player;
class Data;
int bbo_profession(const Json &character);
bool bbo_native_quest(const Data &data, const Json &progress);
std::optional<std::uint32_t> bbo_accepted_quest_state(const Data &data, const Json &progress);
void project_bbo_profession(Player &player);
bool handle_bbo_profession_command(Player &player, const std::vector<std::string> &words);
void refresh_bbo_profession_objectives(Player &player, bool tutor_skill_learned = false);
} // namespace vco::game
