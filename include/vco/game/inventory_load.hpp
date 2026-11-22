#pragma once
#include "vco/game/data.hpp"
namespace vco::game {
struct InventoryLoad {
    double personal = 0, hold = 0;
    bool fits(const InventoryLoad &previous, double personal_limit, double hold_limit) const {
        return (personal <= previous.personal || personal <= personal_limit) &&
               (hold <= previous.hold || hold <= hold_limit);
    }
};
InventoryLoad inventory_load(const Data &data, const Json &character);
} // namespace vco::game
