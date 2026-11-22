#pragma once
#include "vco/game/data.hpp"
namespace vco::game {
// Shared ownership operations for shops, loot, crafting, warehouse and player transfers.
// Callers checkpoint the containing actor transaction before publishing its effects.
class Items {
    const Data &data_;
    Json &character_;

  public:
    Items(const Data &data, Json &character) : data_(data), character_(character) {}
    Json &slots(int view);
    int free_slot(int view) const;
    int owned(const std::string &name) const;
    int owned_in(int view, const std::string &name) const;
    int type(const std::string &name) const;
    bool hold(const std::string &name) const;
    static int capacity(int view);
    bool give(Json item, int view = 0, bool weighted_cost = false);
    bool take(int view, int slot, int amount);
    bool take_owned(const std::string &name, int amount);
    bool take_in(int view, const std::string &name, int amount);
    bool equip(int view, int slot);
    bool can_wear(const std::string &name) const;
    void stow_supplies();
    static Json clone(const Json &item, int amount);
    static bool same_state(const Json &first, const Json &second);
    static bool can_stack(const Json &first, const Json &second);
};
} // namespace vco::game
