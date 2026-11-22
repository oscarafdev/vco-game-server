#include "vco/game/inventory_load.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
Json Player::product(const std::string &name, int amount) const {
    return {{"Name", name},
            {"Amount", amount},
            {"Photo", data.items["Goods"].value(name, Json::object()).value("Photo", 0)},
            {"Cost", 0}};
}
bool Player::can_receive(const Json &products, const Json &consumed, const Json &withdrawals) {
    auto candidate = character();
    Items simulation(data, candidate);
    for (auto &withdrawal : withdrawals) {
        int view = withdrawal["View"];
        if ((view != 1 && view != 3) || !simulation.take(view, withdrawal["Slot"], withdrawal["Amount"]))
            return false;
    }
    for (auto &ingredient : consumed)
        if (!simulation.take_owned(ingredient["Name"], ingredient["Amount"]))
            return false;
    for (auto item : products) {
        int amount = item.value("Amount", 1);
        if (amount < 1)
            return false;
        auto name = item["Name"].get<std::string>();
        int target = simulation.type(name) == 10 ? 1 : 3;
        if (target == 1) {
            for (int i = 0; i < amount; ++i) {
                auto instance = item;
                instance["Amount"] = 1;
                if (!simulation.give(instance, target))
                    return false;
            }
        } else if (!simulation.give(item, target))
            return false;
    }
    return inventory_load(data, candidate)
        .fits(inventory_load(data, character()), properties.value("LoadMax", 100.f), ship_max("Load"));
}
void Player::receive_products(const Json &products) {
    Items items(data, character());
    auto before = character();
    for (auto item : products) {
        auto name = item["Name"].get<std::string>();
        int view = items.type(name) == 10 ? 1 : 3;
        int amount = item.value("Amount", 1);
        if (view == 1) {
            for (int i = 0; i < amount; ++i) {
                auto single = item;
                single["Amount"] = 1;
                if (!items.give(single, view))
                    throw std::runtime_error("Validated equipment capacity changed");
            }
        } else if (!items.give(item, view))
            throw std::runtime_error("Validated inventory capacity changed");
    }
    sync_inventory(before);
    dirty = true;
    quest_state();
}
void Player::claim_loot() {
    if (trading() || stall.open || leaving || properties.value("HP", 0) <= 0)
        return;
    auto &pending = character()["PendingLoot"];
    std::vector<std::string> names;
    for (auto it = pending.begin(); it != pending.end(); ++it)
        names.push_back(it.key());
    for (auto &name : names) {
        int amount = pending[name];
        auto products = Json::array({product(name, amount)});
        if (!can_receive(products))
            continue;
        receive_products(products);
        pending.erase(name);
        send(protocol::system_message(
            data.text("loot.received", "Loot: {0} x {1}.",
                      {std::to_string(amount), data.text("item.name." + name, name)})));
        dirty = true;
    }
    if (!pending.empty())
        send(protocol::system_message(
            data.text("loot.pending", "Your loot is saved. Free space and use /loot to collect it.")));
}
} // namespace vco::game
