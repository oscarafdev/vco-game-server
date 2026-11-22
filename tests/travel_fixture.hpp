#pragma once
#include "vco/game/player.hpp"
inline const vco::Json &fixture_link(vco::game::Data &data, int scene, int destination) {
    for (auto &link : data.links["Links"])
        if (link["Scene"] == scene && link["TargetScene"] == destination)
            return link;
    throw std::runtime_error("Missing original fixture route " + std::to_string(scene) + " to " +
                             std::to_string(destination));
}
inline void fixture_position(vco::game::Player &p, float x, float z) {
    p.stop();
    p.motion = {x, z, x, z, 4};
}
inline void arrive_fixture_route(vco::game::Player &p, int scene) {
    for (int i = 0; i < 1000 && p.scene == scene; ++i) {
        p.motion.started -= std::chrono::hours(1);
        p.tick_movement();
        p.tick_travel();
        auto at = p.motion.now();
        if (p.route.empty() && at.x == p.motion.destination_x && at.z == p.motion.destination_z && !p.arrival)
            break;
    }
}
