#pragma once
#include "vco/game/data.hpp"
namespace vco::game {
struct SceneArrival {
    bool sea;
    Vec3 position;
};
SceneArrival resolve_scene_arrival(Data &data, int scene, std::optional<Vec3> position = {},
                                   bool force_land = false);
} // namespace vco::game
