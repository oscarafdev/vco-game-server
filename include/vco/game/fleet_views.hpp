#pragma once
#include "vco/common.hpp"
namespace vco::game {
// Offers belong to the current NPC interaction and expire when that interaction closes.
struct FleetViews {
    Json market = Json::array(), rebuild = Json::array();
    std::vector<int> dock;
    bool dock_open = false, rebuild_open = false;
    int dye_scene = 0;
};
} // namespace vco::game
