#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/protocol/client_profile.hpp"
#include <algorithm>
#include <limits>

namespace vco::game {
namespace {
const std::string buyback_key = std::to_string(ShopBuyback::view);
constexpr int most_at_once = 99;
constexpr int equipment_bag = 1;
constexpr int item_bag = 3;
constexpr int cargo = 8;

int destination(const Items &items, const std::string &name) {
    return items.hold(name) ? cargo : items.type(name) == 10 ? equipment_bag : item_bag;
}

int maximum_purchase(Player &player, const ShopBuybackEntry &entry) {
    auto &character = player.character();
    const auto name = entry.item.at("Name").get<std::string>();
    Items items(player.data, character);
    const int target = destination(items, name);
    const auto &bag = items.slots(target);
    int room = most_at_once;
    if (target == equipment_bag) {
        room = 0;
        for (int slot = 1; slot <= Items::capacity(target); ++slot)
            room += !bag.contains(std::to_string(slot));
    } else {
        const auto stack = std::find_if(bag.begin(), bag.end(),
                                        [&](const Json &item) { return Items::can_stack(item, entry.item); });
        if (stack == bag.end() && !items.free_slot(target))
            return 0;
        if (stack != bag.end())
            room = std::numeric_limits<int>::max() - stack->value("Amount", 1);
        if (target == cargo) {
            const auto weight = player.data.catalog.value(name, Json::object()).value("Weight", 0);
            const auto capacity = weight > 0
                                      ? std::max(0, (player.ship_max("Load") - player.ship_load()) / weight)
                                      : most_at_once;
            room = std::min(room, capacity);
        } else {
            room = std::min(room, most_at_once);
        }
    }
    return std::max(0, std::min({room, character.value("Money", 0) / entry.unit_price,
                                 entry.item.at("Amount").get<int>()}));
}

void cannot_buy_back(Player &player) {
    player.send(protocol::system_message(
        "Sorry, your load or amount of silver coins is not enough to purchase so much goods.", 1));
}
} // namespace

void Player::open_shop_buyback() {
    if (shop.empty() || protocol::client_variant(data.config) != protocol::ClientVariant::BountyBay)
        return;
    shop[buyback_key] = Json::object();
    shop_buyback.offered_slot = 0;
    send(protocol::Writer(0x1c).u8(ShopBuyback::view).u8(0).u16(ShopBuyback::capacity).data);
    publish_shop_buyback(0);
}

void Player::publish_shop_buyback(std::size_t previous_count) {
    if (!shop.contains(buyback_key))
        return;
    for (std::size_t i = 0; i < previous_count; ++i)
        send(protocol::Writer(0x20).u8(ShopBuyback::view).u32(i + 1).data);
    int slot = 0;
    for (const auto &entry : shop_buyback.entries) {
        ++slot;
        send(data.packets.view_item(ShopBuyback::view, slot,
                                    data.item_properties(entry.item, slot, entry.unit_price)));
    }
}

void Player::remember_shop_sale(const Json &item, int amount, std::int64_t credit) {
    if (credit <= 0 || !shop.contains(buyback_key))
        return;
    const auto previous_count = shop_buyback.entries.size();
    if (previous_count >= ShopBuyback::capacity)
        shop_buyback.entries.pop_front();
    shop_buyback.entries.push_back(
        {Items::clone(item, amount), static_cast<int>(std::max<std::int64_t>(1, credit / amount))});
    shop_buyback.offered_slot = 0;
    publish_shop_buyback(previous_count);
}

void Player::select_shop_buyback(int index) {
    shop_buyback.offered_slot = 0;
    if (!shop.contains(buyback_key) || !require_npc_service("Trade"))
        return;
    set_hand();
    if (index < 1 || static_cast<std::size_t>(index) > shop_buyback.entries.size())
        return;
    const auto &entry = shop_buyback.entries[index - 1];
    const auto maximum = maximum_purchase(*this, entry);
    if (maximum <= 0) {
        cannot_buy_back(*this);
        return;
    }
    shop_buyback.offered_slot = index;
    send(protocol::script("BuyInfo " + buyback_key + " " + std::to_string(index) + " " +
                          std::to_string(entry.unit_price) + " " + std::to_string(maximum)));
}

void Player::buy_back(int index, int amount) {
    if (!shop.contains(buyback_key) || !require_npc_service("Trade") || index < 1 ||
        index != shop_buyback.offered_slot || static_cast<std::size_t>(index) > shop_buyback.entries.size())
        return;
    auto &entry = shop_buyback.entries[index - 1];
    const auto available = entry.item.at("Amount").get<int>();
    amount = std::min(amount, available);
    if (amount <= 0)
        return;
    if (amount > maximum_purchase(*this, entry)) {
        cannot_buy_back(*this);
        return;
    }

    const auto before = character();
    auto updated = before;
    Items items(data, updated);
    const auto bought = Items::clone(entry.item, amount);
    const int target = destination(items, bought.at("Name").get<std::string>());
    if (target == equipment_bag) {
        for (int i = 0; i < amount; ++i)
            if (!items.give(Items::clone(bought, 1), target))
                return;
    } else if (!items.give(bought, target)) {
        return;
    }
    const auto cash = before.value("Money", 0) - static_cast<std::int64_t>(entry.unit_price) * amount;
    updated["Money"] = cash;
    character() = std::move(updated);
    const auto previous_count = shop_buyback.entries.size();
    if (amount == available)
        shop_buyback.entries.erase(shop_buyback.entries.begin() + index - 1);
    else
        entry.item["Amount"] = available - amount;
    // A repeated confirmation must not act on a different entry shifted into this slot.
    shop_buyback.offered_slot = 0;
    set("Money", cash);
    sync_inventory(before);
    price_inventory();
    publish_shop_buyback(previous_count);
    dirty = true;
}
} // namespace vco::game
