#pragma once

namespace vco::game {
struct Player;
enum class BboLevelProjection { initial, changed, scene_ready };
void project_bbo_character_level(Player &player, BboLevelProjection mode = BboLevelProjection::changed);
void notify_bbo_level_up(Player &player);
} // namespace vco::game
