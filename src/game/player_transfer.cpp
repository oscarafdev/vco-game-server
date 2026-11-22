#include "vco/game/player_transfer.hpp"
#include "vco/game/player.hpp"
#include <limits>
namespace vco::game {
namespace {
struct TransferClock {
    Clock::time_point steady = Clock::now();
    std::int64_t wall = std::chrono::duration_cast<std::chrono::milliseconds>(
                            std::chrono::system_clock::now().time_since_epoch())
                            .count();
    Json encode(Clock::time_point at) const {
        if (at == Clock::time_point{})
            return nullptr;
        if (at == Clock::time_point::max())
            return "never";
        return wall + std::chrono::duration_cast<std::chrono::milliseconds>(at - steady).count();
    }
    Clock::time_point decode(const Json &value) const {
        if (value.is_null())
            return {};
        if (value == "never")
            return Clock::time_point::max();
        if (!value.is_number_integer())
            throw std::runtime_error("Invalid transferred deadline");
        auto stamp = value.get<std::int64_t>();
        if (stamp < 0)
            throw std::runtime_error("Invalid transferred deadline epoch");
        auto delta = stamp - wall;
        auto future =
            std::chrono::duration_cast<std::chrono::milliseconds>(Clock::time_point::max() - steady).count();
        auto past = -std::chrono::duration_cast<std::chrono::milliseconds>(steady.time_since_epoch()).count();
        if (delta > future || delta < past)
            throw std::runtime_error("Transferred deadline cannot fit the destination monotonic clock");
        return steady + std::chrono::milliseconds(delta);
    }
    template <class Map> Json encode_map(const Map &entries) const {
        auto rows = Json::array();
        for (auto &[key, at] : entries)
            rows.push_back({key, encode(at)});
        return rows;
    }
    template <class Map> Map decode_map(const Json &rows) const {
        if (!rows.is_array())
            throw std::runtime_error("Invalid transferred timer collection");
        Map entries;
        for (auto &row : rows) {
            if (!row.is_array() || row.size() != 2 ||
                !entries.emplace(row.at(0).template get<typename Map::key_type>(), decode(row.at(1))).second)
                throw std::runtime_error("Invalid or duplicate transferred timer key");
        }
        return entries;
    }
};
int counter(const Json &snapshot, const std::string &key) {
    const auto &value = snapshot.at(key);
    if (!value.is_number_integer())
        throw std::runtime_error("Invalid transferred counter");
    auto number = value.get<std::int64_t>();
    if (number < 0 || number > std::numeric_limits<int>::max())
        throw std::runtime_error("Invalid transferred counter range");
    return number;
}
} // namespace
Json capture_player_transfer(const Player &p) {
    TransferClock clock;
    return {{"Version", 1},
            {"Properties", p.properties},
            {"Walking", p.walking},
            {"Sitting", p.sitting},
            {"ForceLand", p.force_land},
            {"States", clock.encode_map(p.states)},
            {"Skills", clock.encode_map(p.skill_ready)},
            {"Cooling", clock.encode_map(p.cooling)},
            {"NextAttack", clock.encode(p.next_attack)},
            {"LastSecond", clock.encode(p.last_second)},
            {"Logout", clock.encode(p.logout_at)},
            {"Regeneration", p.regeneration_tick},
            {"SupplyClock", p.supply_clock},
            {"VoyageClock", p.voyage_clock},
            {"SuppliesWarned", p.supplies_warned},
            {"Healing", p.heal_pool},
            {"SpHealing", p.sp_pool},
            {"InventorySent", p.inventory_sent},
            {"TradeEnabled", p.trade.enabled},
            {"Cursor",
             {{"Item", p.cursor.item},
              {"View", p.cursor.view},
              {"Slot", p.cursor.slot},
              {"Opened", p.cursor.opened}}},
            {"RecipeView", p.recipe_view},
            {"RecipeShown", p.recipe_shown},
            {"AmmunitionView", p.ammunition_view.snapshot()},
            {"CannonView", p.cannon_view.snapshot()},
            {"ShipView", p.ship_view.snapshot()},
            {"ParcelView", p.parcel_view.snapshot()}};
}
void restore_player_transfer(Player &p, const Json &image) {
    if (!image.is_object() || !image.at("Version").is_number_integer() || image.at("Version") != 1)
        throw std::runtime_error("Unsupported live-player transfer version");
    auto properties = image.at("Properties");
    if (!properties.is_object() || properties.at("Name") != p.character().at("Name") ||
        properties.at("Money") != p.character().at("Money"))
        throw std::runtime_error("Transferred player properties do not match durable character");
    for (auto [value, maximum] :
         std::vector<std::pair<std::string, std::string>>{{"HP", "MaxHP"}, {"SP", "MaxSP"}})
        if (!properties.at(value).is_number_integer() || !properties.at(maximum).is_number_integer() ||
            properties.at(value).get<int>() < 0 ||
            properties.at(value).get<int>() > properties.at(maximum).get<int>())
            throw std::runtime_error("Invalid transferred health or spirit");
    TransferClock clock;
    auto states = clock.decode_map<decltype(p.states)>(image.at("States"));
    auto skills = clock.decode_map<decltype(p.skill_ready)>(image.at("Skills"));
    auto cooling = clock.decode_map<decltype(p.cooling)>(image.at("Cooling"));
    auto next_attack = clock.decode(image.at("NextAttack")),
         last_second = clock.decode(image.at("LastSecond")), logout = clock.decode(image.at("Logout"));
    bool walking = image.at("Walking"), sitting = image.at("Sitting"), force_land = image.at("ForceLand"),
         warned = image.at("SuppliesWarned"), inventory = image.at("InventorySent"),
         trade = image.at("TradeEnabled"), recipe = image.at("RecipeView"), shown = image.at("RecipeShown");
    int regeneration = counter(image, "Regeneration"), supply = counter(image, "SupplyClock"),
        voyage = counter(image, "VoyageClock"), heal = counter(image, "Healing"),
        sp = counter(image, "SpHealing");
    const auto &held = image.at("Cursor");
    InventoryCursor cursor{held.at("Item"), held.at("View"), held.at("Slot"), held.at("Opened")};
    if (cursor.view < 0 || cursor.slot < 0 || (!cursor.item.is_null() && !cursor.item.is_object()))
        throw std::runtime_error("Invalid transferred cursor state");
    auto ammo = p.ammunition_view, cannons = p.cannon_view, ship = p.ship_view, parcels = p.parcel_view;
    ammo.restore(image.at("AmmunitionView"));
    cannons.restore(image.at("CannonView"));
    ship.restore(image.at("ShipView"));
    parcels.restore(image.at("ParcelView"));
    // Publish only after the complete transfer image has validated; malformed state is never partly applied.
    p.properties = std::move(properties);
    p.states = std::move(states);
    p.skill_ready = std::move(skills);
    p.cooling = std::move(cooling);
    p.next_attack = next_attack;
    p.last_second = last_second;
    p.logout_at = logout;
    p.walking = walking;
    p.sitting = sitting;
    p.force_land = force_land;
    p.supplies_warned = warned;
    p.inventory_sent = inventory;
    p.trade.enabled = trade;
    p.recipe_view = recipe;
    p.recipe_shown = shown;
    p.regeneration_tick = regeneration;
    p.supply_clock = supply;
    p.voyage_clock = voyage;
    p.heal_pool = heal;
    p.sp_pool = sp;
    p.cursor = std::move(cursor);
    p.ammunition_view = std::move(ammo);
    p.cannon_view = std::move(cannons);
    p.ship_view = std::move(ship);
    p.parcel_view = std::move(parcels);
}
} // namespace vco::game
