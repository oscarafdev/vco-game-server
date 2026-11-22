#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
const Json *Player::skill_target() {
    auto at = motion.now();
    const Json *target = nullptr;
    float closest = 12.f;
    for (auto &definition : data.monsters) {
        if (definition["Scene"] != scene)
            continue;
        auto &state = data.world->monster(definition);
        float distance = std::hypot(state.x - at.x, state.z - at.z);
        if (state.dead || distance > 12.f)
            continue;
        if (definition["Id"] == combat_target)
            return &definition;
        if (!target || distance < closest) {
            target = &definition;
            closest = distance;
        }
    }
    return target;
}
} // namespace vco::game
