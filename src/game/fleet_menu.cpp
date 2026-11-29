#include "vco/game/items.hpp"
#include "vco/game/client_diagnostics.hpp"
#include "vco/game/player.hpp"
#include <sstream>
namespace vco::game {
void Player::fleet_menu(int target) {
    if (target != talking || !shipyard_service())
        return;
    active_ship();
    talking = target;
    auto &type = ship_type();
    std::ostringstream line;
    auto name = ship_name();
    line << "Your flagship is the " << name << ", a " << type["Label"].get<std::string>() << " of level "
         << type["Tier"] << ": hull " << character()["ShipHull"] << '/' << ship_max("Hull") << ", "
         << type["CannonsPerSide"] << " gun ports a side, room for " << ship_max("Sailors")
         << " sailors. You own " << character()["Fleet"].size() << " of " << data.ships["Rules"]["FleetMax"]
         << " ships.";
    send(protocol::dialogue(target, Json::array({{0, 0, line.str()},
                                                 {2, 241, "Show me the ships for sale"},
                                                 {2, 242, "Visit the dock"},
                                                 {2, 243, "Rebuild my ship"},
                                                 {2, 244, "Paint the hull or dye the sails"},
                                                 {2, 245, "Buy dyes and shipbuilding materials"},
                                                 {2, 139, "Back"}})));
}
bool Player::fleet_option(int target, int option) {
    if (option < 240 || option > 279)
        return false;
    if (target != talking || !shipyard_service())
        return true;
    switch (option) {
    case 240:
        fleet_menu(target);
        break;
    case 241:
        if (!shop.contains("18"))
            open_yard();
        ship_market();
        shipyard_say(target, "The hulls on the slip are listed under Ship. Click one to buy it.", 240);
        break;
    case 242:
        open_dock();
        shipyard_say(target, "Pick a ship and take it out to make it your flagship.", 240);
        break;
    case 243:
        open_rebuild(target);
        break;
    case 244:
        open_dye(target);
        break;
    case 245:
        fleet_supplies(target);
        break;
    default:
        if (option >= 250 && option <= 261) {
            buy_fleet_supply(option - 250);
            fleet_supplies(target);
        } else
            return false;
    }
    return true;
}
bool Player::fleet_command(const std::vector<std::string> &words) {
    const auto &name = words[0];
    auto text = [&](std::size_t first) {
        std::string value;
        for (auto i = first; i < words.size(); ++i) {
            if (i != first)
                value += ' ';
            value += words[i];
        }
        return value;
    };
    if (name == "BuyShip" && words.size() >= 3) {
        buy_ship(std::stoi(words[1]), std::stoi(words[2]) != 0, text(3));
        return true;
    }
    if (name == "ChangeShip" && words.size() == 2) {
        change_ship(std::stoi(words[1]));
        return true;
    }
    if ((name == "QueryRebuildShip" || name == "RebuildShip") && words.size() == 3) {
        if (name == "QueryRebuildShip")
            query_rebuild(std::stoi(words[2]));
        else
            rebuild_ship(std::stoi(words[2]));
        return true;
    }
    if (name == "RebuildStatuary" && words.size() == 2) {
        report_client_gap(*this, "command", name, "unimplemented", {{"Arguments", words}});
        send(protocol::system_message(
            data.text("shipyard.noFigureheads", "The shipwright has no figureheads to fit.")));
        return true;
    }
    if ((name == "ShipDye" || name == "SailDye") && words.size() >= 2) {
        fleet_dye(name == "SailDye", text(1));
        return true;
    }
    return false;
}
void Player::fleet_supplies(int target) {
    if (target != talking || !shipyard_service())
        return;
    Json entries = Json::array({{0, 0,
                                 "Dyes, paint and timber, captain. You carry " +
                                     std::to_string(character().value("Money", 0)) + " gold."}});
    int index = 0;
    for (auto &supply : data.ships["Supplies"]) {
        if (index >= 12)
            break;
        int owned = Items(data, character()).owned_in(3, supply["Item"]);
        std::ostringstream label;
        label << supply["Label"].get<std::string>() << " (" << supply["Price"] << " gold";
        if (owned > 0)
            label << ", you have " << owned;
        label << ')';
        entries.push_back({2, 250 + index++, label.str()});
    }
    entries.push_back({2, 240, "Back"});
    send(protocol::dialogue(target, entries));
}
void Player::buy_fleet_supply(int index) {
    if (!shipyard_service())
        return;
    if (index < 0 || index >= int(data.ships["Supplies"].size()))
        return;
    auto supply = data.ships["Supplies"][index];
    Json products = Json::array({{{"Name", supply["Item"]}, {"Photo", supply["Photo"]}, {"Amount", 1}}});
    if (!can_receive(products)) {
        send(protocol::system_message(data.text("inventory.bagFull", "Your bag is full.")));
        return;
    }
    if (!pay_shipyard(supply["Price"]))
        return;
    receive_products(products);
    dirty = true;
}
} // namespace vco::game
