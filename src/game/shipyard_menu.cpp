#include "vco/game/player.hpp"
#include <sstream>
namespace vco::game {
void Player::shipyard_say(int target, const std::string &message, int back) {
    send(protocol::dialogue(target, Json::array({{0, 0, message}, {2, back, "Back"}, {2, 127, "Goodbye"}})));
}
void Player::shipyard_menu(int target) {
    if (target != talking || !shipyard_service())
        return;
    ensure_ship();
    talking = target;
    auto &c = character();
    std::string name = ship_name();
    auto status = data.text("shipyard.status",
                            "{0}: hull {1}/{2}, sails {3}/{4}, crew {5}/{6} ({7} wounded), cannons {8}.",
                            {name, std::to_string(c["ShipHull"].get<int>()), std::to_string(ship_max("Hull")),
                             std::to_string(c["ShipSail"].get<int>()), std::to_string(ship_max("Sail")),
                             std::to_string(c["Sailors"].get<int>()), std::to_string(ship_max("Sailors")),
                             std::to_string(c["SailorsWounded"].get<int>()),
                             std::to_string(c["CannonsLeft"].get<int>() + c["CannonsRight"].get<int>())});
    Json entries = Json::array(
        {{0, 0, status},
         {2, 120, data.text("shipyard.buy", "Buy cannons and ammunition")},
         {2, 121,
          data.text("shipyard.repair", "Repair hull and sails ({0} silver)",
                    {std::to_string(ship_repair_cost())})},
         {2, 122,
          data.text("shipyard.hire", "Hire sailors ({0} silver each)", {std::to_string(sailor_cost())})},
         {2, 128, data.text("shipyard.heal", "Tend wounded sailors")},
         {2, 123, data.text("shipyard.dismiss", "Dismiss sailors")},
         {2, 124,
          data.text("shipyard.rename", "Rename ship ({0} silver)",
                    {std::to_string(data.sea_data["Rules"]["RenamePrice"].get<int>())})},
         {2, 125, data.text("shipyard.sails", "Change sails")},
         {2, 240, data.text("shipyard.fleet", "Ships, dock and refit")},
         {2, 126, data.text("npc.option.Sail", "Sail off")},
         {2, 127, data.text("npc.option.Bye", "Goodbye")}});
    if (!character()["Tutorial"].is_null())
        entries.insert(entries.begin() + 1,
                       Json::array({2, data.tutorial_rules["TutorialOption"],
                                    data.text("tutorial.menu", "Read the captain's guide")}));
    send(protocol::dialogue(target, entries));
}
void Player::sail_cloths(int target) {
    if (target != talking || !shipyard_service())
        return;
    Json entries = Json::array({{0, 0, "Which sails shall we bend on, captain?"}});
    int index = 140;
    for (auto &cloth : data.sea_data["SailCloths"]) {
        if (index > 179)
            break;
        std::string mark = cloth["Cloth"] == character()["SailCloth"] ? " (current)"
                           : cloth["Price"].get<int>() > 0
                               ? " (" + std::to_string(cloth["Price"].get<int>()) + " gold)"
                               : "";
        entries.push_back({2, index++, cloth["Name"].get<std::string>() + mark});
    }
    entries.push_back({2, 139, "Back"});
    send(protocol::dialogue(target, entries));
}
bool Player::shipyard_option(int target, int option) {
    if (option < 120 || option > 179)
        return false;
    if (target != talking || !shipyard_service())
        return true;
    ensure_ship();
    switch (option) {
    case 120:
        open_yard();
        shipyard_say(target,
                     "Cannons are on the first shelf, ammunition on the second. Click an item to buy it.");
        break;
    case 121:
        ask_ship_repair();
        break;
    case 122:
        ask_sailors();
        break;
    case 123:
        ask_sailors(true);
        break;
    case 128:
        heal_sailors();
        shipyard_menu(target);
        break;
    case 124:
        send(protocol::script("ShowRenameShip RenameShip Pleasenametheship:"));
        break;
    case 125:
        sail_cloths(target);
        break;
    case 126:
        close_menu();
        sail_off();
        break;
    case 127:
        close_menu();
        send(protocol::dialogue(
            target, Json::array({{0, 0, "Fair winds, " + character()["Name"].get<std::string>() + "."}})));
        break;
    case 139:
        shipyard_menu(target);
        break;
    default:
        if (option < 140 || option - 140 >= int(data.sea_data["SailCloths"].size()))
            return false;
        dye_sail(std::to_string(data.sea_data["SailCloths"][option - 140]["Cloth"].get<int>()));
        sail_cloths(target);
    }
    return true;
}
} // namespace vco::game
