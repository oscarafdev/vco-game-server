#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::open_dye(int target) {
    if (target != talking || !shipyard_service())
        return;
    (void)target;
    active_ship();
    fleet_views.dye_scene = scene;
    ship_views();
    for (auto [name, sail] :
         std::array<std::pair<const char *, bool>, 2>{{{"ShipDye", false}, {"SailDye", true}}}) {
        send(data.packets.table_clear(name));
        Json rows = Json::array();
        for (auto &dye : data.ships["Dyes"])
            if (dye["Sail"] == sail && rows.size() < 12) {
                std::string resource;
                if (!dye["Item"].get<std::string>().empty())
                    resource =
                        dye["Item"].get<std::string>() + " " + std::to_string(dye["ItemCount"].get<int>());
                rows.push_back({dye["Key"], std::to_string(dye["Value"].get<int>()), resource});
            }
        if (!rows.empty())
            send(data.packets.table_rows(name, rows));
    }
    send(protocol::script("ShowShipDye"));
}
void Player::fleet_dye(bool sail, std::string key) {
    if (!shipyard_service())
        return;
    active_ship();
    std::replace(key.begin(), key.end(), '\3', ' ');
    key = protocol::trim_text(key);
    const Json *dye = nullptr;
    for (auto &entry : data.ships["Dyes"])
        if (entry["Sail"] == sail && (entry["Key"] == key || protocol::equal_text(entry["Label"], key) ||
                                      std::to_string(entry["Value"].get<int>()) == key))
            dye = &entry;
    if (!dye) {
        send(protocol::system_message(sail ? "The shipwright has no such sail cloth."
                                           : "The shipwright has no such paint."));
        return;
    }
    if (fleet_views.dye_scene != scene || sea) {
        send(protocol::system_message(
            data.text("shipyard.shipwrightOnly", "Only a shipwright can do that for you.")));
        return;
    }
    if (!sail && !ship_type()["Dyeable"].get<bool>()) {
        send(protocol::system_message(
            data.text("shipyard.colourLocked", "Current ship colour cannot be changed.")));
        return;
    }
    if (sail ? character()["SailCloth"] == (*dye)["Value"] : active_ship()["Color"] == (*dye)["Value"]) {
        send(protocol::system_message(sail ? "Your ship already carries those sails."
                                           : "Your ship already has that colour."));
        return;
    }
    Items items(data, character());
    std::string resource = (*dye)["Item"];
    int count = (*dye)["ItemCount"], available = items.owned_in(3, resource);
    if (!resource.empty() && available < count) {
        std::string label = resource;
        for (auto &supply : data.ships["Supplies"])
            if (supply["Item"] == resource)
                label = supply["Label"];
        send(protocol::system_message("You need " + std::to_string(count) + " x " + label + " for that."));
        return;
    }
    if (!pay_shipyard((*dye)["Price"]))
        return;
    auto before = character();
    if (!resource.empty())
        items.take_in(3, resource, count);
    if (sail) {
        character()["SailCloth"] = (*dye)["Value"];
        active_ship()["SailCloth"] = (*dye)["Value"];
        properties["S/SailTex"] = (*dye)["Value"];
    } else
        active_ship()["Color"] = (*dye)["Value"];
    sync_inventory(before);
    ship_views();
    dirty = true;
    auto what = (*dye)["Label"].get<std::string>();
    if (what.empty())
        what = (*dye)["Key"];
    send(protocol::system_message((sail ? "New sails were bent on: " : "The hull was painted: ") + what +
                                  "."));
}
} // namespace vco::game
