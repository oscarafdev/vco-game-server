#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
void Player::cancel_interaction() {
    cancel_work();
    combat_target = pending_resource = pending_talk = 0;
}
void Player::start_attack(int id) {
    auto definition = data.world->definition(id);
    if (!definition || sea || properties.value("HP", 0) <= 0 || (*definition)["Scene"] != scene ||
        data.world->monster(*definition).dead)
        return;
    cancel_interaction();
    close_menu();
    combat_target = id;
    tick_combat();
}
void Player::tick_combat() {
    if (!combat_target)
        return;
    auto definition = data.world->definition(combat_target);
    if (!definition || sea || properties.value("HP", 0) <= 0 || (*definition)["Scene"] != scene ||
        data.world->monster(*definition).dead) {
        cancel_interaction();
        return;
    }
    auto &state = data.world->monster(*definition);
    auto at = motion.now();
    float reach =
        data.rules["Combat"][properties.value("FightSkill", std::string{}) == "SKILL_SHOT" ? "RangedReach"
                                                                                           : "MeleeReach"];
    if (std::hypot(at.x - state.x, at.z - state.z) <= reach) {
        attack(*definition, state);
        return;
    }
    Point destination = route.empty() ? Point{motion.destination_x, motion.destination_z} : route.back();
    if (std::hypot(destination.x - state.x, destination.z - state.z) <= reach * .9f)
        return;
    auto navigation = data.navigation(scene);
    auto path = navigation ? navigation->to_range({at.x, at.z}, {state.x, state.z}, height, reach * .85f)
                           : std::nullopt;
    if (!path) {
        cancel_interaction();
        stop();
        return;
    }
    route.assign(path->begin(), path->end());
    next_segment();
}
void Player::play_action(int action, bool attack) {
    sitting = false;
    auto at = motion.now();
    route.clear();
    motion.move_to(at.x, at.z);
    send(protocol::move(1, at.x, at.z, 0, motion.heading_now()));
    send(protocol::play_action(1, action, attack));
    data.world->emit(scene, protocol::move(object, at.x, at.z, 0, motion.heading_now()), this);
    data.world->emit(scene, protocol::play_action(object, action, attack), this);
}
} // namespace vco::game
