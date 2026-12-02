#include "vco/game/player.hpp"
#include <sstream>
namespace vco::game {
std::string Player::command_refusal(const Json &type) const {
    if (data.skill(character(), "SKILL_NAVIGATE") < type["Voyage"].get<int>()) {
        return "You need Voyage Level " + std::to_string(type["Voyage"].get<int>()) + " to steer a " +
               type["Label"].get<std::string>() + ".";
    }
    if (data.skill(character(), type["SecondSkillKey"]) < type["SecondSkill"].get<int>()) {
        std::ostringstream text;
        text << "You need " << (type["Kind"] == 1 ? "Eloquence" : "Sea Battle") << " Level "
             << type["SecondSkill"] << " to command a " << type["Label"].get<std::string>() << '.';
        return text.str();
    }
    return "";
}
bool Player::may_command(const Json &type) {
    auto refusal = command_refusal(type);
    if (refusal.empty())
        return true;
    send(protocol::system_message(refusal));
    return false;
}
void Player::ship_market() {
    if (!shipyard_service())
        return;
    if (shop.contains("22"))
        return;
    active_ship();
    fleet_views.market = Json::array();
    shop["22"] = Json::object();
    send(protocol::Writer(0x1c).u8(22).u8(0).u16(18).data);
    for (auto &type : data.ships["Ships"]) {
        if (!type["Sold"].get<bool>() || fleet_views.market.size() >= 18)
            continue;
        fleet_views.market.push_back(type);
        int index = fleet_views.market.size();
        shop["22"][std::to_string(index)] = {
            {"Name", type["Name"]}, {"Cost", type["Price"]}, {"Photo", type["Photo"]}, {"Yard", true}};
        send(data.packets.view_item(22, index,
                                    data.packets.known(Json{{"Name", type["Name"]},
                                                            {"Index", index},
                                                            {"Amount", 1},
                                                            {"Photo", type["Photo"]},
                                                            {"Kind", 0},
                                                            {"ItemType", 17},
                                                            {"Cost", type["Price"]},
                                                            {"ShowPrice", type["Price"]},
                                                            {"Level", type["Tier"]},
                                                            {"ShipType", type["Name"]},
                                                            {"ShipKind", type["Kind"]},
                                                            {"S/MaxHP", type["Hull"]},
                                                            {"S/MaxSailHP", type["Sail"]},
                                                            {"NumSailorMax", type["Sailors"]},
                                                            {"CabinCannonMax", type["Cannons"]},
                                                            {"S/LoadMax", type["Load"]}})));
    }
}
void Player::buy_ship(int index, bool flagship, std::string name) {
    if (!shipyard_service())
        return;
    active_ship();
    if (!shop.contains("22") || index < 1 || index > int(fleet_views.market.size())) {
        send(protocol::system_message(
            data.text("shipyard.showShipsFirst", "Ask a shipwright to show you the ships for sale first.")));
        return;
    }
    auto type = fleet_views.market[index - 1];
    auto &fleet = character()["Fleet"];
    if (fleet.size() >= data.ships["Rules"]["FleetMax"].get<std::size_t>()) {
        send(protocol::system_message("The dock has no room: you already own " +
                                      std::to_string(fleet.size()) + " ships."));
        return;
    }
    if (!may_command(type))
        return;
    std::replace(name.begin(), name.end(), '\3', ' ');
    name = protocol::trim_text(name);
    if (name.empty())
        name = type["Label"].get<std::string>().substr(0, 16);
    if (!protocol::latin1_name(name, 16)) {
        send(protocol::system_message(
            data.text("ship.nameLength", "A ship name must be 1 to 16 letters long.")));
        return;
    }
    if (!pay_shipyard(type["Price"]))
        return;
    auto owned = data.owned_ship_defaults;
    owned["Model"] = type["Model"];
    owned["Name"] = name;
    owned["Port"] = data.ships["Rules"]["Port"];
    owned["SailCloth"] = 2900000;
    owned["CannonName"] = character()["CannonName"];
    fleet.push_back(owned);
    if (flagship && !sea) {
        switch_ship(int(fleet.size()) - 1);
        send(protocol::system_message("The " + name +
                                      " is yours and now your flagship. She carries no cannons yet."));
    } else
        send(protocol::system_message("The " + name + " is yours. She is waiting in the dock."));
    dirty = true;
    if (fleet_views.dock_open)
        open_dock();
}
void Player::open_dock() {
    if (!shipyard_service())
        return;
    active_ship();
    if (fleet_views.dock_open)
        send(protocol::Writer(0x1d).u8(19).data);
    fleet_views.dock_open = true;
    fleet_views.dock = {character()["ActiveShip"].get<int>()};
    auto &fleet = character()["Fleet"];
    for (int i = 0; i < int(fleet.size()) && fleet_views.dock.size() < 8; ++i)
        if (i != character()["ActiveShip"])
            fleet_views.dock.push_back(i);
    send(protocol::Writer(0x1c).u8(19).u8(0).u16(8).data);
    int slot = 0;
    for (int index : fleet_views.dock) {
        auto &owned = fleet[index];
        const Json *type = nullptr;
        for (auto &entry : data.ships["Ships"])
            if (entry["Model"] == owned["Model"])
                type = &entry;
        if (!type)
            throw std::runtime_error("Unknown docked ship");
        std::string name = index == character()["ActiveShip"] ? character().value("ShipName", std::string{})
                                                              : owned.value("Name", std::string{});
        if (name.empty())
            name = character()["Name"].get<std::string>() + "'s ship";
        std::string port = owned.value("Port", std::string{});
        if (port.empty())
            port = data.ships["Rules"]["Port"];
        ++slot;
        send(data.packets.view_item(19, slot,
                                    data.packets.known(Json{{"Index", slot},
                                                            {"Name", name},
                                                            {"Photo", (*type)["Photo"]},
                                                            {"Amount", 1},
                                                            {"Pierage", 0},
                                                            {"ShipType", (*type)["Name"]},
                                                            {"PortCity", port},
                                                            {"Level", (*type)["Tier"]}})));
    }
}
void Player::switch_ship(int index) {
    ensure_ship();
    auto &c = character();
    auto &old = active_ship();
    for (auto [owned_key, character_key] :
         std::array<std::pair<const char *, const char *>, 7>{{{"Name", "ShipName"},
                                                               {"Hull", "ShipHull"},
                                                               {"Sail", "ShipSail"},
                                                               {"SailCloth", "SailCloth"},
                                                               {"CannonsLeft", "CannonsLeft"},
                                                               {"CannonsRight", "CannonsRight"},
                                                               {"CannonName", "CannonName"}}})
        old[owned_key] = c[character_key];
    c["ActiveShip"] = index;
    auto &now = active_ship();
    c["ShipName"] = now["Name"];
    c["ShipHull"] =
        now["Hull"].get<int>() < 0 ? ship_max("Hull") : std::min(now["Hull"].get<int>(), ship_max("Hull"));
    c["ShipSail"] =
        now["Sail"].get<int>() < 0 ? ship_max("Sail") : std::min(now["Sail"].get<int>(), ship_max("Sail"));
    c["SailCloth"] = now["SailCloth"];
    int ports = ship_type()["CannonsPerSide"];
    c["CannonsLeft"] = std::clamp(now["CannonsLeft"].get<int>(), 0, ports);
    c["CannonsRight"] = std::clamp(now["CannonsRight"].get<int>(), 0, ports);
    if (!now["CannonName"].get<std::string>().empty())
        c["CannonName"] = now["CannonName"];
    properties["S/SailTex"] = c["SailCloth"];
    ensure_ship();
    set("NumSailor", c["Sailors"]);
    set("NumSailorBad", c["SailorsWounded"]);
    ship_views();
    refresh_stats();
    dirty = true;
}
void Player::change_ship(int index) {
    if (!shipyard_service())
        return;
    if (!fleet_views.dock_open || index < 1 || index > int(fleet_views.dock.size())) {
        send(protocol::system_message(
            data.text("shipyard.visitDock", "Visit the dock at a shipyard to change ships.")));
        return;
    }
    int chosen = fleet_views.dock[index - 1];
    if (chosen == character()["ActiveShip"]) {
        send(protocol::system_message(
            data.text("shipyard.alreadyFlagship", "That ship is already your flagship.")));
        return;
    }
    if (sea) {
        send(protocol::system_message(data.text("shipyard.portOnly", "You can only change ships in port.")));
        return;
    }
    switch_ship(chosen);
    send(protocol::system_message("The " + character()["ShipName"].get<std::string>() + " (" +
                                  ship_type()["Label"].get<std::string>() + ") is now your flagship."));
}
void Player::close_fleet_views() {
    if (fleet_views.dock_open)
        send(protocol::Writer(0x1d).u8(19).data);
    if (fleet_views.rebuild_open)
        send(protocol::Writer(0x1d).u8(28).data);
    fleet_views = {};
}
} // namespace vco::game
