#include "vco/game/equipment_state.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::repair_equipment(int tool_view, int view, int slot) {
    if (view == 11 || view == 10) {
        ask_ship_repair();
        return;
    }
    // Stall transfers are handled by the multi-actor exchange service, never by an NPC debit.
    if (tool_view == 16 || !stall.browsing.expired()) {
        repair_at_stall(view, slot);
        return;
    }
    bool yard = false;
    for (auto &npc : data.npcs)
        if (npc["Id"] == talking && !npc["Shop"].is_null() && npc["Shop"].contains("18"))
            yard = true;
    if (shop.empty() && !yard) {
        send(protocol::system_message(
            data.text("repair.findRepairer", "Find a merchant or a stall that repairs equipment.")));
        return;
    }
    if (!require_npc_service("Trade"))
        return;
    Items items(data, character());
    auto key = std::to_string(slot);
    if ((view != 1 && view != 4) || !items.slots(view).contains(key) ||
        equipment_maximum(data, items.slots(view)[key]) <= 0) {
        send(protocol::system_message(data.text("repair.cannotRepair", "That item cannot be repaired.")));
        return;
    }
    auto &item = items.slots(view)[key];
    if (data.catalog[item["Name"].get<std::string>()].value("Unrepairable", 0) != 0) {
        send(protocol::system_message(data.text("repair.unrepairable", "This article is unrepairable.")));
        return;
    }
    int lost = equipment_maximum(data, item) - equipment_durability(data, item);
    if (lost <= 0) {
        send(protocol::system_message(data.text("repair.notNeeded", "That item does not need repairing.")));
        return;
    }
    int cost = std::max(1, lost * data.ships["Rules"]["RepairPricePerPoint"].get<int>());
    int money = character()["Money"];
    if (money < cost) {
        send(protocol::system_message("Not enough money: the repair costs " + std::to_string(cost) +
                                      " gold."));
        return;
    }
    item["WearLoss"] = 0;
    character()["Money"] = money - cost;
    set("Money", character()["Money"]);
    int maximum = equipment_maximum(data, item);
    send(data.packets.view_item(
        view, slot, data.packets.known(Json{{"DFG", maximum}, {"DFGMax", maximum}, {"DFGAlert", 0}}), true));
    refresh_stats();
    send(protocol::system_message("Your equipment was repaired for " + std::to_string(cost) + " gold."));
    dirty = true;
}
} // namespace vco::game
