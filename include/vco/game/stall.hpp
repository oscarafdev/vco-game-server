#pragma once
#include "vco/common.hpp"
#include <map>
#include <memory>
namespace vco::game {
struct Player;
struct StallEntry {
    bool buying = false;
    int bag_slot = 0;
    std::string name;
    int photo = 0, amount = 1, done = 0, price = 0;
    int published_done = 0;
    int remaining() const {
        return amount - done;
    }
};
struct Stall {
    std::map<int, StallEntry> entries;
    std::weak_ptr<Player> browsing;
    bool open = false, view_open = false;
    int repair_price = -1;
    std::uint64_t generation = 0;
};
std::string article_key(const std::string &text);
} // namespace vco::game
