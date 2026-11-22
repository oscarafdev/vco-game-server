#pragma once
#include "vco/common.hpp"
#include <map>
#include <memory>
namespace vco::game {
struct Player;
struct TradeOffer {
    int view, slot, amount;
    Json item;
};
struct Trade {
    std::weak_ptr<Player> partner, requested;
    std::map<int, TradeOffer> offers;
    int money = 0;
    bool ready = false, confirmed = false, enabled = true;
    std::uint64_t generation = 0;
};
} // namespace vco::game
