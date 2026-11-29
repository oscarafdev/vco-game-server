#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <sstream>
namespace vco::game {
void Player::rebuild_result(bool close, const std::string &message) {
    send(protocol::script(std::string("RebuildShipResult ") + (close ? "1 " : "0 ") +
                          protocol::ui_token(message)));
    if (close) {
        if (fleet_views.rebuild_open)
            send(protocol::Writer(0x1d).u8(28).data);
        fleet_views.rebuild_open = false;
        fleet_views.rebuild = Json::array();
    }
}
void Player::open_rebuild(int target) {
    if (target != talking || !shipyard_service())
        return;
    active_ship();
    if (fleet_views.rebuild_open)
        send(protocol::Writer(0x1d).u8(28).data);
    fleet_views.rebuild_open = false;
    fleet_views.rebuild = Json::array();
    int next = ship_type()["Tier"].get<int>() + 1;
    const Json *step = nullptr;
    for (auto &entry : data.ships["Rebuilds"])
        if (entry["Tier"] == next)
            step = &entry;
    bool any = std::any_of(data.ships["Ships"].begin(), data.ships["Ships"].end(),
                           [&](const Json &entry) { return entry["Tier"] == next; });
    if (!step || !any) {
        shipyard_say(target, "Your ship has been rebuilt as far as her frames allow.", 240);
        return;
    }
    auto &tiers = data.ships["Rules"]["RebuildTiers"];
    if (std::find(tiers.begin(), tiers.end(), next) == tiers.end()) {
        std::string where;
        for (auto &city : (*step)["Cities"]) {
            if (!where.empty())
                where += ", ";
            where += city.get<std::string>();
        }
        if (where.empty())
            where = "another port";
        shipyard_say(target,
                     "This yard cannot rebuild a ship to level " + std::to_string(next) + ". Sail to " +
                         where + ".",
                     240);
        return;
    }
    fleet_views.rebuild_open = true;
    std::ostringstream materials;
    bool first = true;
    for (auto [collection, prefix] : std::array<std::pair<const char *, const char *>, 2>{
             {{"Timber", "ConsResWood"}, {"Metal", "ConsResMetal"}}})
        for (auto &level : (*step)[collection]) {
            if (!first)
                materials << ' ';
            first = false;
            materials << prefix << ',' << level << ',' << (*step)["Count"];
        }
    send(protocol::Writer(0x1c).u8(28).u8(0).u16(12).data);
    for (int kind = 0; kind < 3; ++kind)
        for (auto &type : data.ships["Ships"])
            if (type["Kind"] == kind && type["Tier"] == next) {
                fleet_views.rebuild.push_back(type);
                int index = fleet_views.rebuild.size();
                send(data.packets.view_item(28, index,
                                            data.packets.known(Json{{"Index", index},
                                                                    {"Name", type["Name"]},
                                                                    {"Photo", type["Photo"]},
                                                                    {"Amount", 1},
                                                                    {"ShipKind", kind},
                                                                    {"ShipType", type["Name"]},
                                                                    // DLG_SHIPREBUILD renders a 3D preview of the
                                                                    // selected hull; without these the client reads
                                                                    // an undefined model id and crashes.
                                                                    {"Model", type["Model"]},
                                                                    {"ShipModel", type["Model"]},
                                                                    {"S/SailTex", character().value("SailCloth", 2900000)},
                                                                    {"S/Flag", 0},
                                                                    {"RatioSailHP", 100},
                                                                    {"Level", next},
                                                                    {"ShipRebuildCost", (*step)["Silver"]},
                                                                    {"ShipRebuildRes", materials.str()}})));
                break;
            }
    send(protocol::script("ShowRebuildShip"));
}
void Player::query_rebuild(int index) {
    if (!shipyard_service())
        return;
    if (!fleet_views.rebuild_open || index < 1 || index > int(fleet_views.rebuild.size()))
        return;
    auto &type = ship_type();
    auto &target = fleet_views.rebuild[index - 1];
    std::ostringstream effect;
    effect << "RebuildShipEffect Hull " << target["Hull"].get<int>() - type["Hull"].get<int>() << " Sail "
           << target["Sail"].get<int>() - type["Sail"].get<int>() << " Cannon "
           << target["Cannons"].get<int>() - type["Cannons"].get<int>() << " Load "
           << target["Load"].get<int>() - type["Load"].get<int>();
    send(protocol::script(effect.str()));
}
void Player::rebuild_ship(int index) {
    if (!shipyard_service())
        return;
    if (!fleet_views.rebuild_open || index < 1 || index > int(fleet_views.rebuild.size())) {
        send(protocol::system_message(
            data.text("shipyard.inspectFirst", "Ask a shipwright to look at your ship first.")));
        return;
    }
    auto target = fleet_views.rebuild[index - 1];
    auto &rules = data.ships["Rules"];
    const Json *step = nullptr;
    for (auto &entry : data.ships["Rebuilds"])
        if (entry["Tier"] == target["Tier"])
            step = &entry;
    if (sea) {
        rebuild_result(false, "The ship can only be rebuilt in port.");
        return;
    }
    if (!step || target["Tier"].get<int>() != ship_type()["Tier"].get<int>() + 1 ||
        std::find(rules["RebuildTiers"].begin(), rules["RebuildTiers"].end(), target["Tier"]) ==
            rules["RebuildTiers"].end()) {
        rebuild_result(true, "This ship cannot be rebuilt any further here.");
        return;
    }
    auto refusal = command_refusal(target);
    if (!refusal.empty()) {
        rebuild_result(false, refusal);
        return;
    }
    auto &owned = active_ship();
    if (std::max({owned["LevelMove"].get<int>(), owned["LevelFight"].get<int>(),
                  owned["LevelLoad"].get<int>()}) < (*step)["AttributeLevel"].get<int>()) {
        rebuild_result(false, "One of the ship's Maneuverability, Weapon or Structure levels must reach " +
                                  std::to_string((*step)["AttributeLevel"].get<int>()) + " first.");
        return;
    }
    if (character().value("Money", 0) < (*step)["Silver"].get<int>()) {
        rebuild_result(false, "Not enough money: the rebuild costs " +
                                  std::to_string((*step)["Silver"].get<int>()) + " silver coins.");
        return;
    }
    std::vector<std::string> materials;
    for (auto collection : {"Timber", "Metal"})
        for (auto &level : (*step)[collection])
            if (level.get<int>() >= 1 && level.get<int>() <= int(rules[collection].size()))
                materials.push_back(rules[collection][level.get<int>() - 1]);
    int count = (*step)["Count"];
    Items items(data, character());
    for (auto &material : materials) {
        int amount = items.owned_in(3, material);
        if (amount < count) {
            std::string label = material;
            for (auto &supply : data.ships["Supplies"])
                if (supply["Item"] == material)
                    label = supply["Label"];
            rebuild_result(false, "You need " + std::to_string(count) + " x " + label + " for the rebuild.");
            return;
        }
    }
    auto before = character();
    for (auto &material : materials)
        items.take_in(3, material, count);
    pay_shipyard((*step)["Silver"]);
    active_ship()["Model"] = target["Model"];
    character()["SailCloth"] = rules["PlainSailCloth"];
    active_ship()["SailCloth"] = rules["PlainSailCloth"];
    properties["S/SailTex"] = rules["PlainSailCloth"];
    for (auto key : {"CannonsLeft", "CannonsRight"})
        character()[key] =
            std::clamp(character()[key].get<int>(), 0, ship_type()["CannonsPerSide"].get<int>());
    ship_hull(ship_max("Hull"));
    ship_sail(ship_max("Sail"));
    sync_inventory(before);
    ship_views();
    dirty = true;
    std::string name = ship_name();
    rebuild_result(true, "The " + name + " was rebuilt into a " + target["Label"].get<std::string>() + ".");
    std::ostringstream message;
    message << "The " << name << " is now a " << target["Label"].get<std::string>() << ": hull "
            << ship_max("Hull") << ", sail " << ship_max("Sail") << ", " << target["Cannons"]
            << " gun ports, load " << ship_max("Load") << '.';
    send(protocol::system_message(message.str()));
}
} // namespace vco::game
