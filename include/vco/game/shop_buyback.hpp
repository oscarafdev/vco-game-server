#pragma once
#include "vco/common.hpp"
#include <deque>

namespace vco::game {
struct ShopBuybackEntry {
    Json item;
    int unit_price;
};

// The original BBO history lives for the character's current session.
struct ShopBuyback {
    static constexpr int view = 48;
    static constexpr int capacity = 18;
    std::deque<ShopBuybackEntry> entries;
    int offered_slot = 0;
};
} // namespace vco::game
