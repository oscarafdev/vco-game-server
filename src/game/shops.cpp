#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::open_shop(const Json &stock) {
    if (!require_npc_service("Trade"))
        return;
    close_booth();
    close_warehouse();
    set_hand();
    for (auto it = shop.begin(); it != shop.end(); ++it)
        send(protocol::Writer(0x1d).u8(std::stoi(it.key())).data);
    shop = Json::object();
    for (auto it = stock.begin(); it != stock.end(); ++it) {
        int view = std::stoi(it.key());
        int capacity = view == 21 ? 6 : 18;
        send(protocol::Writer(0x1c).u8(view).u8(0).u16(capacity).data);
        shop[it.key()] = Json::object();
        for (std::size_t i = 0; i < std::min<std::size_t>(it.value().size(), capacity); ++i) {
            std::string name = it.value()[i];
            auto goods = data.items["Goods"].value(name, Json::object());
            int price = shop_price(name);
            int photo = goods.value("Photo", 0);
            shop[it.key()][std::to_string(i + 1)] = {{"Name", name}, {"Photo", photo}, {"Cost", price}};
            Json item = {{"Name", name}, {"Photo", photo}, {"Amount", 1}};
            send(data.packets.view_item(view, i + 1, data.item_properties(item, i + 1, price)));
        }
        if (view == 21) {
            std::string marks =
                "GoodsInfo " + std::to_string(data.rules["Economy"]["TradeTaxPercent"].get<int>());
            for (auto &entry : shop[it.key()]) {
                std::string name = entry["Name"];
                bool allowed = data.catalog.value(name, Json::object()).value("Level", 1) <=
                               std::max(1, unique("US_TRADE"));
                marks += ' ';
                marks += std::to_string(
                    allowed ? data.items["Goods"].value(name, Json::object()).value("Price", 10) : 0);
            }
            send(protocol::script(marks));
        }
    }
    price_inventory();
    open_shop_buyback();
}
void Player::buy(int view, int index, int amount) {
    if (view == ShopBuyback::view) {
        buy_back(index, amount);
        return;
    }
    if (view == 16) {
        buy_from_stall(index, amount);
        return;
    }
    if (!service_range() || amount < 1)
        return;
    auto key = std::to_string(view), slot = std::to_string(index);
    if (!shop.contains(key) || !shop[key].contains(slot))
        return;
    auto entry = shop[key][slot];
    if (entry.value("Yard", false) ? !shipyard_service() : !require_npc_service("Trade"))
        return;
    std::string name = entry["Name"];
    int price = entry["Cost"];
    if (entry.value("Yard", false)) {
        ensure_ship();
        auto &c = character();
        amount = std::clamp(amount, 1, 99);
        if (view == 20) {
            std::int64_t cost = std::int64_t(price) * amount,
                         added = std::int64_t(entry.value("Lot", 10)) * amount;
            int previous = c["Ammunition"].value(name, 0);
            if (cost > c.value("Money", 0) || added > 2147483647 - previous)
                return;
            c["Money"] = c.value("Money", 0) - cost;
            c["Ammunition"][name] = previous + added;
            set("Money", c["Money"]);
            ship_views();
            dirty = true;
            prologue_state();
            return;
        }
        if (view == 18) {
            for (auto &cannon : data.sea_data["Cannons"])
                if (cannon["Name"] == name) {
                    int grade = cannon["Grade"];
                    if (grade > std::max(1, unique("US_CANNON")) ||
                        grade > std::max(1, ship_type()["Tier"].get<int>()))
                        return;
                    if (c["CannonName"] != name) {
                        c["CannonsLeft"] = 0;
                        c["CannonsRight"] = 0;
                    }
                    int mounted = 0;
                    for (int i = 0; i < amount; ++i) {
                        auto side = c["CannonsLeft"].get<int>() <= c["CannonsRight"].get<int>()
                                        ? "CannonsLeft"
                                        : "CannonsRight";
                        if (c[side].get<int>() >= ship_type()["CannonsPerSide"].get<int>() ||
                            c.value("Money", 0) < price)
                            break;
                        c[side] = c[side].get<int>() + 1;
                        c["Money"] = c.value("Money", 0) - price;
                        ++mounted;
                    }
                    if (mounted) {
                        c["CannonName"] = name;
                        set("Money", c["Money"]);
                        ship_views();
                        dirty = true;
                    }
                    return;
                }
        }
        return;
    }
    auto &c = character();
    if (amount > most_buyable(entry)) {
        send(protocol::system_message(
            "Sorry, your load or amount of silver coins is not enough to purchase so much goods.", 1));
        return;
    }
    std::int64_t total = std::int64_t(price) * amount;
    if (total > c.value("Money", 0))
        return;
    Items items(data, c);
    int target = items.type(name) == 10 ? 1 : items.hold(name) ? 8 : 3;
    auto before = c;
    bool added = true;
    if (target == 1) {
        for (int i = 0; i < amount; ++i)
            if (!items.give({{"Name", name}, {"Photo", entry["Photo"]}, {"Amount", 1}}, target)) {
                added = false;
                break;
            }
    } else {
        added = items.give({{"Name", name},
                            {"Photo", entry["Photo"]},
                            {"Amount", amount},
                            {"Cost", target == 8 ? price : 0}},
                           target, target == 8);
    }
    if (!added) {
        c = std::move(before);
        return;
    }
    c["Money"] = c.value("Money", 0) - total;
    set("Money", c["Money"]);
    sync_inventory(before);
    price_inventory();
    dirty = true;
    prologue_state();
}
void Player::sell(int shop_view, int view, int index, int amount) {
    if (shop_view == 16) {
        sell_to_stall(view, index, amount);
        return;
    }
    if (shop_view == ShopBuyback::view || !require_npc_service("Trade") ||
        !shop.contains(std::to_string(shop_view)) ||
        (view != 1 && view != 2 && view != 3 && view != 8))
        return;
    Items items(data, character());
    auto &bag = items.slots(view);
    auto key = std::to_string(index);
    if (!bag.contains(key))
        return;
    const auto available = bag[key].value("Amount", 1);
    // BBO's original single-item popup hides the quantity field and sends zero.
    if (amount == 0 && available == 1 && shop_view == 17 && view == 3 &&
        protocol::client_variant(data.config) == protocol::ClientVariant::BountyBay)
        amount = 1;
    if (amount <= 0 || amount > available)
        return;
    auto item = bag[key];
    auto name = item["Name"].get<std::string>();
    bool goods = items.type(name) == 14;
    if (goods != shop.contains("21"))
        return;
    int unit = sale_price(name);
    std::int64_t profit =
        goods && item.value("Cost", 0) > 0 ? std::int64_t(unit - item.value("Cost", 0)) * amount : 0;
    auto before = character();
    items.take(view, index, amount);
    auto money =
        std::min<std::int64_t>(data.rules["Economy"].value("SilverCap", 2100000000),
                               std::int64_t(character().value("Money", 0)) + std::int64_t(unit) * amount);
    character()["Money"] = money;
    set("Money", money);
    sync_inventory(before);
    if (profit > 0)
        gain_skill("SKILL_SPEECHCRAFT",
                   profit * data.rules["Skills"].value("EloquenceExperiencePerProfit", 1));
    remember_shop_sale(item, amount, money - before.value("Money", 0));
    price_inventory();
    dirty = true;
}
} // namespace vco::game
