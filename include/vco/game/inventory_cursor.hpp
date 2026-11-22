#pragma once
#include "vco/common.hpp"
namespace vco::game {
struct InventoryCursor {
    Json item;
    int view = 0, slot = 0;
    bool opened = false;
};
} // namespace vco::game
