#include "vco/game/player.hpp"
namespace vco::game {
Json Data::naval_item(const Json &definition, int slot, int amount, bool cannon,
                      std::optional<int> cost) const {
    std::string name = definition["Name"];
    Json item = {{"Name", name},     {"Index", slot},
                 {"Amount", amount}, {"Photo", definition["Photo"]},
                 {"Kind", 0},        {"ItemType", cannon ? 13 : 16}};
    if (cannon) {
        if (cost) {
            item["ShipArmType"] = 6;
            item["AT"] = definition["Attack"];
            item["Level"] = definition["Grade"];
            item["ShotTime"] = int(definition["ReloadSeconds"].get<float>() * 1000);
            item["FireAngle"] = definition["FireAngle"];
            item["Flight"] = definition["Range"];
        } else {
            item["AT"] = definition["Attack"];
            item["DFG"] = 100;
            item["DFGMax"] = 100;
            item["CoolingKind"] = 0;
            item["ShipArmType"] = 6;
        }
    }
    item = extend_item(std::move(item), name);
    if (cannon && !cost) {
        item["ShotTime"] = int(definition["ReloadSeconds"].get<float>() * 1000);
        item["FireAngle"] = definition["FireAngle"];
        item["Flight"] = definition["Range"];
    }
    if (cost) {
        item["Cost"] = *cost;
        item["ShowPrice"] = *cost;
    }
    return packets.known(item);
}
int Player::ammunition_index(const std::string &name) const {
    for (std::size_t i = 0; i < data.sea_data["Ammunition"].size(); ++i)
        if (data.sea_data["Ammunition"][i]["Name"] == name)
            return i + 1;
    return 0;
}
bool Player::select_ammunition(int index, int side) {
    ensure_ship();
    auto &types = data.sea_data["Ammunition"];
    if (index < 1 || index > int(types.size()))
        return false;
    std::string name = types[index - 1]["Name"];
    if (character()["Ammunition"].value(name, 0) <= 0)
        return false;
    if (side <= 0)
        character()["AmmunitionLeft"] = name;
    if (side == -1 || side == 1)
        character()["AmmunitionRight"] = name;
    for (auto [property, field] : std::array<std::pair<const char *, const char *>, 2>{
             {{"AmmoIndexL", "AmmunitionLeft"}, {"AmmoIndexR", "AmmunitionRight"}}})
        if (data.packets.has(property))
            set(property, ammunition_index(character()[field]));
    dirty = true;
    return true;
}
void Player::ship_views() {
    auto &c = character();
    if (!c["Prologue"].is_null() && c["Prologue"]["Step"] != "Completed" &&
        c["Prologue"]["Step"] != "Skipped" && !c["Prologue"].value("ShipReceived", false))
        return;
    ensure_ship();
    Json ammunition = Json::object(), cannons = Json::object();
    for (auto &definition : data.sea_data["Ammunition"]) {
        std::string name = definition["Name"];
        int amount = c["Ammunition"].value(name, 0), slot = ammunition_index(name);
        if (amount > 0)
            ammunition[std::to_string(slot)] = data.naval_item(definition, slot, amount, false);
    }
    auto cannon = data.sea_data["DefaultCannon"];
    for (auto &definition : data.sea_data["Cannons"])
        if (definition["Name"] == c["CannonName"])
            cannon = definition;
    for (auto [slot, field] :
         std::array<std::pair<int, const char *>, 2>{{{4, "CannonsLeft"}, {5, "CannonsRight"}}}) {
        int amount = c[field];
        if (amount > 0)
            cannons[std::to_string(slot)] = data.naval_item(cannon, slot, amount, true);
    }
    for (auto *view : {&ammunition_view, &cannon_view, &ship_view}) {
        Json rows = view == &ammunition_view ? ammunition
                    : view == &cannon_view   ? cannons
                                             : Json{{"1", ship_details()}};
        for (auto &packet : view->replace(data.packets, rows))
            send(std::move(packet));
    }
    if (data.packets.has("AmmoIndexL"))
        set("AmmoIndexL", ammunition_index(c["AmmunitionLeft"]));
    if (data.packets.has("AmmoIndexR"))
        set("AmmoIndexR", ammunition_index(c["AmmunitionRight"]));
}
} // namespace vco::game
