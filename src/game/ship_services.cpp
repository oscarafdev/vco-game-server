#include "vco/game/player.hpp"
namespace vco::game {
bool Player::shipyard_service() {
    if (!service_range())
        return false;
    auto &p = character()["Prologue"];
    if (!p.is_null() && scene == data.prologue["DeckScene"] && talking == data.prologue["Crew"] &&
        p.value("ShipReceived", false))
        return true;
    const auto npc = data.npc(talking);
    if (npc && !npc->at("Shop").is_null() && npc->at("Shop").contains("18"))
        return true;
    send(protocol::system_message(
        data.text("interaction.serviceUnavailable", "This character does not offer that service.")));
    return false;
}
bool Player::pay_shipyard(std::int64_t cost) {
    if (cost <= 0)
        return true;
    if (cost > character().value("Money", 0)) {
        send(protocol::system_message("Not enough money: that costs " + std::to_string(cost) + " gold."));
        return false;
    }
    character()["Money"] = character().value("Money", 0) - cost;
    set("Money", character()["Money"]);
    dirty = true;
    return true;
}
int Player::sailor_cost() {
    return ship_type()["Tier"].get<int>() <= data.sea_data["Rules"]["FreeServiceTier"].get<int>()
               ? 0
               : data.sea_data["Rules"]["SailorPrice"].get<int>();
}
int Player::ship_repair_cost() {
    int damage = std::max(0, ship_max("Hull") - character()["ShipHull"].get<int>()) +
                 std::max(0, ship_max("Sail") - character()["ShipSail"].get<int>());
    return ship_type()["Tier"].get<int>() <= data.sea_data["Rules"]["FreeServiceTier"].get<int>()
               ? 0
               : damage * data.sea_data["Rules"]["RepairPricePerPoint"].get<int>();
}
void Player::ask_ship_repair() {
    if (!shipyard_service())
        return;
    ensure_ship();
    if (character()["ShipHull"] >= ship_max("Hull") && character()["ShipSail"] >= ship_max("Sail")) {
        send(protocol::system_message(
            data.text("shipyard.noRepairs", "Your ship does not need any repairs.")));
        return;
    }
    send(protocol::script("RepairShipInfo RepairFee:" + std::to_string(ship_repair_cost())));
}
void Player::repair_ship() {
    if (!shipyard_service())
        return;
    ensure_ship();
    if (character()["ShipHull"] >= ship_max("Hull") && character()["ShipSail"] >= ship_max("Sail")) {
        send(protocol::system_message(
            data.text("shipyard.noRepairs", "Your ship does not need any repairs.")));
        return;
    }
    if (sea) {
        send(protocol::system_message(
            data.text("shipyard.repairAtShipyard", "The ship can only be repaired at a shipyard.")));
        return;
    }
    int cost = ship_repair_cost();
    if (!pay_shipyard(cost))
        return;
    ship_hull(ship_max("Hull"));
    ship_sail(ship_max("Sail"));
    send(protocol::system_message(data.text(
        "shipyard.repaired", "Your ship was repaired for {0} silver coins.", {std::to_string(cost)})));
}
void Player::ask_sailors(bool dismiss) {
    if (!shipyard_service())
        return;
    if (dismiss ? character().value("Sailors", 0) <= 0
                : character().value("Sailors", 0) + character().value("SailorsWounded", 0) >=
                      ship_max("Sailors")) {
        send(protocol::system_message(dismiss ? "You have no sailors to dismiss."
                                              : "Your ship cannot carry more sailors."));
        return;
    }
    send(protocol::script(dismiss ? "ShowFireSailor " + std::to_string(character()["Sailors"].get<int>())
                                  : "SailorPrice " + std::to_string(sailor_cost())));
}
void Player::change_sailors(int amount, bool dismiss) {
    if (!shipyard_service() || amount <= 0)
        return;
    int healthy = character()["Sailors"], wounded = character()["SailorsWounded"];
    amount = std::min(amount, dismiss ? healthy : ship_max("Sailors") - healthy - wounded);
    if (amount <= 0) {
        if (!dismiss)
            send(protocol::system_message(
                data.text("ship.sailorsFull", "Your ship cannot carry more sailors.")));
        return;
    }
    if (!dismiss && !pay_shipyard(std::int64_t(amount) * sailor_cost()))
        return;
    sailors(healthy + (dismiss ? -amount : amount), wounded);
    send(protocol::system_message(data.text("shipyard.crewChanged", "You now have {0} healthy sailors.",
                                            {std::to_string(character()["Sailors"].get<int>())})));
}
void Player::heal_sailors() {
    if (!shipyard_service())
        return;
    int wounded = character()["SailorsWounded"];
    if (wounded <= 0) {
        send(
            protocol::system_message(data.text("ship.noWoundedSailors", "None of your sailors is wounded.")));
        return;
    }
    if (!pay_shipyard(std::int64_t(wounded) * sailor_cost() / 2))
        return;
    sailors(character()["Sailors"].get<int>() + wounded, 0);
    send(protocol::system_message(std::to_string(wounded) + " wounded sailor(s) are fit for duty again."));
}
void Player::rename_ship(const std::string &value) {
    auto name = protocol::trim_text(value);
    if (!protocol::latin1_name(name, 16)) {
        send(protocol::system_message(
            data.text("ship.nameLength", "A ship name must be 1 to 16 letters long.")));
        return;
    }
    if (name == ship_name())
        return;
    if (!pay_shipyard(data.sea_data["Rules"]["RenamePrice"]))
        return;
    character()["ShipName"] = name;
    ship_views();
    if (sea && data.packets.has("S/Name"))
        set("S/Name", name);
    send(protocol::system_message("Your ship is now called " + name + "."));
}
void Player::dye_sail(const std::string &cloth) {
    for (auto &entry : data.sea_data["SailCloths"])
        if (std::to_string(entry["Cloth"].get<int>()) == cloth || entry["Item"] == cloth ||
            entry["Name"] == cloth) {
            if (character()["SailCloth"] == entry["Cloth"]) {
                send(protocol::system_message(
                    data.text("ship.sameSails", "Your ship already carries those sails.")));
                return;
            }
            if (!pay_shipyard(entry["Price"]))
                return;
            character()["SailCloth"] = entry["Cloth"];
            properties["S/SailTex"] = entry["Cloth"];
            ship_views();
            if (sea)
                set("S/SailTex", entry["Cloth"]);
            send(protocol::system_message("New sails were bent on: " + entry["Name"].get<std::string>() +
                                          ". You will see them when you next put to sea."));
            dirty = true;
            return;
        }
    send(protocol::system_message(
        data.text("shipyard.noSailCloth", "The shipwright has no such sail cloth.")));
}
bool Player::ship_service_command(const std::vector<std::string> &words) {
    const auto &name = words[0];
    if ((name == "BuySailor" || name == "FireSailor") && words.size() == 2) {
        change_sailors(std::stoi(words[1]), name == "FireSailor");
        return true;
    }
    if (name == "RepairShip") {
        repair_ship();
        return true;
    }
    if (name == "Repair" &&
        (words.size() == 1 || (words.size() == 4 && (words[2] == "11" || words[2] == "10")))) {
        ask_ship_repair();
        return true;
    }
    if (name == "RenameShip" && words.size() >= 2) {
        std::string text;
        for (std::size_t i = 1; i < words.size(); ++i) {
            if (i > 1)
                text += ' ';
            text += words[i];
        }
        rename_ship(text);
        return true;
    }
    return false;
}
} // namespace vco::game
