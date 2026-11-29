#include "vco/game/equipment_state.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
void Player::wear_equipment() {
    auto &rules = data.ships["Rules"];
    if (rules["WearChance"].get<double>() <= 0 || data.random_unit() >= rules["WearChance"].get<double>())
        return;
    bool changed = false;
    auto &worn = character()["Bags"]["4"];
    for (auto it = worn.begin(); it != worn.end(); ++it) {
        auto &item = it.value();
        std::string name = item["Name"];
        auto metadata = data.catalog.value(name, Json::object());
        int maximum = equipment_maximum(data, item), before = equipment_durability(data, item),
            kind = metadata.value("Kind", 0);
        if (maximum <= 0 || before <= 0)
            continue;
        int care = kind == 3 ? unique("US_SEWING2") : kind >= 5 && kind <= 8 ? unique("US_FOUNDRY2") : 0;
        if (data.chance(5 * care))
            continue;
        item["WearLoss"] = maximum - before + 1;
        changed = true;
        Json update = {
            {"DFG", before - 1},
            {"DFGMax", maximum},
            {"DFGAlert", 100 * (before - 1) <= maximum * rules["WearAlertPercent"].get<int>() ? 1 : 0}};
        send(data.packets.view_item(4, std::stoi(it.key()), data.packets.known(update), true));
        int alert = maximum * rules["WearAlertPercent"].get<int>() / 100;
        if (before - 1 == 0)
            send(protocol::system_message(
                data.text("equipment.wornOut", "A piece of your equipment is worn out. Have it repaired."),
                1));
        else if (before > alert && before - 1 <= alert)
            send(protocol::system_message(
                data.text("equipment.badlyWorn",
                          "A piece of your equipment is badly worn. Have it repaired soon."),
                1));
    }
    if (changed) {
        dirty = true;
        refresh_stats();
    }
}
} // namespace vco::game
