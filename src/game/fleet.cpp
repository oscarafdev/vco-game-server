#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
std::string Player::ship_name() const {
    auto name = character().value("ShipName", std::string{});
    return name.empty() ? character().value("Name", std::string("Player")) + "'s ship" : name;
}
Json &Player::active_ship() {
    auto &c = character();
    if (!c.contains("Fleet") || !c["Fleet"].is_array() || c["Fleet"].empty()) {
        auto owned = data.owned_ship_defaults;
        owned["Model"] = data.config["World"]["ShipModel"];
        owned["Port"] = data.ships["Rules"]["Port"];
        c["Fleet"] = Json::array({owned});
        c["ActiveShip"] = 0;
    }
    int index = c.value("ActiveShip", 0);
    if (index < 0 || index >= int(c["Fleet"].size())) {
        index = 0;
        c["ActiveShip"] = 0;
    }
    return c["Fleet"][index];
}
const Json &Player::ship_type() {
    auto &owned = active_ship();
    for (auto &type : data.ships["Ships"])
        if (type["Model"] == owned["Model"])
            return type;
    throw std::runtime_error("Unknown owned ship model");
}
int Player::ship_max(const std::string &stat) {
    auto &type = ship_type();
    auto &owned = active_ship();
    auto &rules = data.ships["Rules"];
    int fight = owned.value("LevelFight", 1) - 1, move = owned.value("LevelMove", 1) - 1,
        load = owned.value("LevelLoad", 1) - 1;
    if (stat == "Hull")
        return type["Hull"].get<int>() + rules["WeaponHull"].get<int>() * fight +
               rules["StructureHull"].get<int>() * load;
    if (stat == "Sail")
        return type["Sail"].get<int>() + rules["ManeuverSail"].get<int>() * move +
               rules["WeaponSail"].get<int>() * fight;
    if (stat == "Load")
        return type["Load"].get<int>() + rules["StructureLoad"].get<int>() * load +
               20 * unique("US_HALIEUTICS2");
    return type.value(stat, 0);
}
int Player::ship_load() {
    Items items(data, character());
    int load = 0;
    for (auto view : {3, 8})
        for (auto &item : items.slots(view)) {
            auto name = item["Name"].get<std::string>();
            if (view == 3 && !items.hold(name))
                continue;
            load += (data.catalog.contains(name) ? data.catalog[name].value("Weight", 0) : 0) *
                    item.value("Amount", 1);
        }
    return load;
}
void Player::ensure_ship() {
    auto &c = character();
    auto &rules = data.sea_data["Rules"];
    active_ship();
    for (auto key : {"CannonsLeft", "CannonsRight"})
        if (c.value(key, -1) < 0)
            c[key] = std::min(rules["StartCannonsPerSide"].get<int>(), rules["CannonsPerSide"].get<int>());
    if (c.value("CannonName", std::string{}).empty())
        c["CannonName"] = data.sea_data["DefaultCannon"]["Name"];
    if (!c.contains("Ammunition") || c["Ammunition"].is_null())
        c["Ammunition"] = {
            {data.sea_data["DefaultAmmunition"]["Name"].get<std::string>(), rules["StartAmmunition"]}};
    for (auto key : {"AmmunitionLeft", "AmmunitionRight"}) {
        auto name = c.value(key, std::string{});
        if (c["Ammunition"].value(name, 0) <= 0) {
            c[key] = "";
            for (auto &type : data.sea_data["Ammunition"]) {
                auto n = type["Name"].get<std::string>();
                if (c["Ammunition"].value(n, 0) > 0) {
                    c[key] = n;
                    break;
                }
            }
        }
    }
    if (c.value("ShipHull", -1) < 0)
        c["ShipHull"] = ship_max("Hull");
    if (c.value("ShipSail", -1) < 0)
        c["ShipSail"] = ship_max("Sail");
    int maximum = std::max(1, ship_max("Sailors"));
    c["SailorsWounded"] = std::clamp(c.value("SailorsWounded", 0), 0, maximum);
    c["Sailors"] = std::clamp(c.value("Sailors", 10), 0, maximum - c["SailorsWounded"].get<int>());
}
Json Player::ship_details() {
    ensure_ship();
    auto &c = character();
    auto &type = ship_type();
    auto &owned = active_ship();
    std::string name = ship_name();
    int hull = std::min(c["ShipHull"].get<int>(), ship_max("Hull")),
        sail_hp = std::min(c["ShipSail"].get<int>(), ship_max("Sail"));
    Json details = {{"Name", name},
                    {"S/Name", name},
                    {"Index", 1},
                    {"Amount", 1},
                    {"Model", type["Model"]},
                    {"ShipModel", type["Model"]},
                    {"Photo", type["Photo"]},
                    {"S/Photo", type["Photo"]},
                    {"ShipType", type["Name"]},
                    {"ShipKind", type["Kind"]},
                    {"Level", type["Tier"]},
                    {"S/Level", type["Tier"]},
                    {"S/Color", owned["Color"]},
                    {"S/SailTex", c["SailCloth"]},
                    {"S/Flag", 0},
                    {"S/MastFront", type["MastFront"]},
                    {"S/MastMiddle", type["MastMiddle"]},
                    {"S/MastBack", type["MastBack"]},
                    {"RatioSailHP", 100 * sail_hp / std::max(1, ship_max("Sail"))},
                    {"S/HP", hull},
                    {"S/MaxHP", ship_max("Hull")},
                    {"S/SailHP", sail_hp},
                    {"S/MaxSailHP", ship_max("Sail")},
                    {"S/NumCannonL", c["CannonsLeft"]},
                    {"S/NumCannonR", c["CannonsRight"]},
                    {"CabinCannonMax", type["Cannons"]},
                    {"NumSailor", c["Sailors"]},
                    {"NumSailorMax", ship_max("Sailors")},
                    {"NumSailorBad", c["SailorsWounded"]},
                    {"S/BumpPower", 0},
                    {"S/SailDrive", type["Square"]},
                    {"S/Sail1Drive", type["Triangular"]},
                    {"S/OarDrive", 0},
                    {"S/Load", ship_load()},
                    {"S/LoadMax", ship_max("Load")},
                    {"S/RotSpeed", type["Turning"]}};
    for (auto stat : {"Move", "Fight", "Load"}) {
        auto level_key = std::string("Level") + stat, experience_key = std::string("Exp") + stat;
        int level = owned.value(level_key, 1);
        details[level_key] = level;
        details[experience_key] = owned.value(experience_key, 0);
        details[std::string("ExpMax") + stat] = data.experience_next(level);
    }
    Json known = Json::object();
    for (auto it = details.begin(); it != details.end(); ++it)
        if (data.packets.has(it.key()))
            known[it.key()] = it.value();
    return known;
}
Json Player::ship_properties() {
    ensure_ship();
    auto result = properties;
    auto assign = [&](const Json &values) {
        for (auto it = values.begin(); it != values.end(); ++it)
            if (data.packets.has(it.key()))
                result[it.key()] = it.value();
    };
    // Preserve the reference insertion order as well as values: native property
    // callbacks can run while the ship's visual components are being assembled.
    assign(Json{{"Model", data.config["World"]["ShipModel"]},
                {"ShipModel", data.config["World"]["ShipModel"]},
                {"Dead", 0},
                {"AutoDrive", properties.value("AutoDrive", 0)},
                {"RatioSailHP", 100},
                {"RatioShipHP", 100},
                {"RatioSailorHP", 100 * character()["Sailors"].get<int>() /
                                      std::max(1, character()["Sailors"].get<int>() +
                                                      character()["SailorsWounded"].get<int>())},
                {"RatioHP", 100},
                {"ShipSpeedAdj", sea_stance == 1 ? .3f : sail},
                {"S/Name", character()["Name"].get<std::string>() + "'s ship"},
                {"SailState", 0},
                {"Bumping", 0},
                {"MarineStrategy", sea_stance},
                {"S/ModelCannonL", 0},
                {"S/ModelCannonR", 0},
                {"S/NumCannonL", 0},
                {"S/NumCannonR", 0},
                {"S/SailTex", properties.value("S/SailTex", 2900000)},
                {"S/Flag", 0},
                {"S/RandSeed", 1},
                {"S/FishNet", 0},
                {"S/ShipDamage", 0},
                {"S/Level", 0},
                {"S/MastFront", 2211101},
                {"S/MastMiddle", 2211401},
                {"S/MastBack", 2211101},
                {"HaveConsTask", 0},
                {"SDamageReduce", 0},
                {"SDamageAdd", 0},
                {"FireAnchor", 0},
                {"RotSpeedAdd", 0}});
    auto &c = character();
    auto gun = cannon();
    auto &type = ship_type();
    assign(Json{{"S/Name", ship_name()},
                {"S/SailTex", c["SailCloth"]},
                {"S/ModelCannonL", gun["Model"]},
                {"S/ModelCannonR", gun["Model"]},
                {"S/NumCannonL", c["CannonsLeft"]},
                {"S/NumCannonR", c["CannonsRight"]},
                {"RatioShipHP", 100 * c["ShipHull"].get<int>() / std::max(1, ship_max("Hull"))},
                {"RatioSailHP", 100 * c["ShipSail"].get<int>() / std::max(1, ship_max("Sail"))},
                {"RatioSailorHP", 100 * c["Sailors"].get<int>() /
                                      std::max(1, c["Sailors"].get<int>() + c["SailorsWounded"].get<int>())},
                {"NumSailor", c["Sailors"]},
                {"NumSailorBad", c["SailorsWounded"]},
                {"AmmoIndexL", ammunition_index(c["AmmunitionLeft"])},
                {"AmmoIndexR", ammunition_index(c["AmmunitionRight"])}});
    assign(Json{{"Model", type["Model"]},
                {"ShipModel", type["Model"]},
                {"S/Level", type["Tier"]},
                {"S/Color", active_ship()["Color"]},
                {"S/MastFront", type["MastFront"]},
                {"S/MastMiddle", type["MastMiddle"]},
                {"S/MastBack", type["MastBack"]}});
    return result;
}
float Player::ship_speed() {
    ensure_ship();
    auto &rules = data.sea_data["Rules"];
    auto &type = ship_type();
    auto &c = character();
    float reference = std::max(1.f, rules["ReferencePropulsion"].get<float>());
    float drive = 1.f + (type["Triangular"].get<float>() + type["Square"].get<float>() - reference) /
                            reference * rules["PropulsionWeight"].get<float>();
    float cloth = rules["NoSailSpeedFactor"].get<float>() +
                  (1.f - rules["NoSailSpeedFactor"].get<float>()) *
                      std::clamp(float(c["ShipSail"].get<int>()) / std::max(1, ship_max("Sail")), 0.f, 1.f);
    int needed = ship_max("Sailors") / 2 + 1;
    float crew = std::clamp(float(c["Sailors"].get<int>()) / std::max(1, needed),
                            rules["NoCrewSpeedFactor"].get<float>(), 1.f);
    float cargo = 1.f, limit = rules["OverloadPercent"].get<float>() / 100,
          carried = float(ship_load()) / std::max(1, ship_max("Load"));
    if (carried > limit && limit < 1)
        cargo = std::clamp(1.f - (1.f - rules["FullLoadSpeedFactor"].get<float>()) * (carried - limit) /
                                     (1.f - limit),
                           rules["FullLoadSpeedFactor"].get<float>(), 1.f);
    float effective = sea_stance == 1 ? .3f : sail;
    float strategy = sea_stance == 2   ? std::max(1.f, rules["PursuitSpeedFactor"].get<float>())
                     : sea_stance == 3 ? std::max(1.f, rules["FullSpeedFactor"].get<float>())
                                       : 1.f;
    return std::max(rules["MinimumSpeed"].get<float>(), data.config["World"]["ShipSpeed"].get<float>() *
                                                            std::max(.1f, drive) * effective * cloth * crew *
                                                            cargo * strategy);
}
int Player::ship_turn() {
    auto &rules = data.sea_data["Rules"];
    float damage =
              std::clamp(float(character()["ShipHull"].get<int>()) / std::max(1, ship_max("Hull")), 0.f, 1.f),
          wrecked = rules["WreckedTurnFactor"];
    return std::clamp(int(ship_type()["Turning"].get<int>() * rules["TurnRatePerPoint"].get<float>() *
                          (wrecked + (1 - wrecked) * damage)),
                      30, 1800);
}
} // namespace vco::game
