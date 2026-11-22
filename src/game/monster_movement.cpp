#include "vco/game/world.hpp"
namespace vco::game {
void World::update_position(const Json &definition, Monster &state) {
    if (!state.motion)
        return;
    auto at = state.motion->now();
    state.x = at.x;
    state.z = at.z;
    if (auto navigation = data_.navigation(definition["Scene"]))
        state.y = navigation->height({state.x, state.z}).value_or(state.y);
}
void World::next_segment(const Json &definition, Monster &state) {
    if (!state.motion || state.route.empty())
        return;
    auto at = state.route.front();
    state.route.pop_front();
    state.motion->move_to(at.x, at.z);
    emit(definition["Scene"],
         protocol::place(definition["Id"], state.x, state.y, state.z, at.x, at.z, state.motion->speed,
                         state.motion->heading, state.motion->heading));
}
void World::walk(const Json &definition, Monster &state, Point target, bool fled) {
    update_position(definition, state);
    auto navigation = data_.navigation(definition["Scene"]);
    auto route = navigation ? navigation->route({state.x, state.z}, target, state.y) : std::nullopt;
    if (!route)
        return;
    state.fled = fled;
    state.motion =
        Motion{state.x, state.z, state.x, state.z, data_.rules["Combat"]["FleeSpeed"].get<float>()};
    state.route.assign(route->begin(), route->end());
    next_segment(definition, state);
}
void World::tick_movement() {
    for (auto &[id, state] : monsters_) {
        if (!state.motion)
            continue;
        auto &d = *definition(id);
        update_position(d, state);
        if (state.dead) {
            state.motion.reset();
            state.route.clear();
            continue;
        }
        if (state.x != state.motion->destination_x || state.z != state.motion->destination_z)
            continue;
        if (!state.route.empty())
            next_segment(d, state);
        else
            state.motion.reset();
    }
}
void World::stop(const Json &definition, Monster &state) {
    if (!state.motion)
        return;
    update_position(definition, state);
    state.motion.reset();
    state.route.clear();
    emit(definition["Scene"], protocol::place(definition["Id"], state.x, state.y, state.z, state.x, state.z));
}
} // namespace vco::game
