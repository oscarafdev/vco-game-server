#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
int Player::shop_price(const std::string &name) const {
    int price = data.items["Goods"].value(name, Json::object()).value("Price", 10);
    auto metadata = data.catalog.value(name, Json::object());
    if (metadata.value("ItemType", 1) == 14 &&
        data.skill(character(), "SKILL_SPEECHCRAFT") >= 10 * std::max(1, metadata.value("Level", 1)) - 4)
        price = std::max(1, price * (100 - data.rules["Economy"].value("TradeDiscountPercent", 10)) / 100);
    return price;
}
int Player::most_buyable(const Json &entry) {
    std::string name = entry["Name"];
    int cost = entry["Cost"], room = 99;
    if (entry.value("Yard", false)) {
        ensure_ship();
        if (entry.value("YardView", 0) == 18) {
            room = 0;
            for (auto &cannon : data.sea_data["Cannons"])
                if (cannon["Name"] == name &&
                    cannon["Grade"].get<int>() <= std::max(1, unique("US_CANNON")) &&
                    cannon["Grade"].get<int>() <= std::max(1, ship_type()["Tier"].get<int>()))
                    room = 2 * ship_type()["CannonsPerSide"].get<int>() -
                           (character()["CannonName"] == name ? character()["CannonsLeft"].get<int>() +
                                                                    character()["CannonsRight"].get<int>()
                                                              : 0);
        }
        return cost <= 0 ? 0 : std::max(0, std::min(room, character().value("Money", 0) / cost));
    }
    Items items(data, character());
    auto metadata = data.catalog.value(name, Json::object());
    if (items.type(name) == 14 && metadata.value("Level", 1) > std::max(1, unique("US_TRADE"))) {
        send(protocol::system_message(
            data.text("shop.skillTooLow", "Purchasing Skill Level insufficient, cannot Purchase the Goods!"),
            1));
        return 0;
    }
    int view = items.hold(name) ? 8 : items.type(name) == 10 ? 1 : 3;
    auto &bag = items.slots(view);
    bool stack = std::any_of(bag.begin(), bag.end(), [&](auto &item) { return item["Name"] == name; });
    if (view == 1) {
        room = 0;
        for (int i = 1; i <= Items::capacity(1); ++i)
            if (!bag.contains(std::to_string(i)))
                ++room;
    } else if (!stack && !items.free_slot(view))
        room = 0;
    else if (view == 8) {
        int weight = metadata.value("Weight", 0);
        room = weight <= 0 ? 99 : std::max(0, (ship_max("Load") - ship_load()) / weight);
        auto &prologue = character()["Prologue"];
        if (scene == data.prologue["DeckScene"] && !prologue.is_null() && prologue["Step"] != "Completed" &&
            prologue["Step"] != "Skipped" && name == "IDName00004590")
            room = std::min(room, data.prologue["ProvisionCount"].get<int>());
    }
    int most = std::max(0, std::min(room, cost > 0 ? character().value("Money", 0) / cost : 99));
    if (most <= 0)
        send(protocol::system_message(
            data.text("shop.loadOrSilver",
                      "Sorry, your load or amount of silver coins is not enough to purchase so much goods."),
            1));
    return most;
}
int Player::sale_price(const std::string &name) {
    auto &economy = data.rules["Economy"];
    std::int64_t base = data.items["Goods"].value(name, Json::object()).value("Price", 10);
    bool stocked = false;
    for (auto &shelf : shop)
        for (auto &entry : shelf)
            if (entry["Name"] == name)
                stocked = true;
    if (Items(data, character()).type(name) != 14 || stocked)
        return std::max<std::int64_t>(1, base * economy["SellBackPercent"].get<int>() / 100);
    auto price = base;
    int level = data.catalog.value(name, Json::object()).value("Level", 1);
    if (data.skill(character(), "SKILL_SPEECHCRAFT") >= 10 * std::max(1, level) - 4)
        price = price * (100 + economy["TradeBonusPercent"].get<int>()) / 100;
    price = std::min(price, base * economy["TradePriceCapFactor"].get<int>());
    return std::max<std::int64_t>(1, price * (100 - economy["TradeTaxPercent"].get<int>()) / 100);
}
void Player::price_inventory() {
    if (shop.empty())
        return;
    Items items(data, character());
    for (int view : {1, 2, 3, 8})
        for (auto it = items.slots(view).begin(); it != items.slots(view).end(); ++it) {
            std::string name = it.value()["Name"];
            Json prices = {
                {"ShowPrice", (items.type(name) == 14) == shop.contains("21") ? sale_price(name) : 0}};
            if (view == 8)
                prices["Cost"] = it.value().value("Cost", 0);
            send(data.packets.view_item(view, std::stoi(it.key()), prices, true));
        }
}
} // namespace vco::game
