#include "vco/game/player.hpp"
namespace vco::game {
void Player::gain_ship(const std::string &attribute, std::int64_t amount) {
    if (amount <= 0 || !character()["Fleet"].is_array() ||
        (attribute != "Move" && attribute != "Fight" && attribute != "Load"))
        return;
    auto &owned = active_ship();
    std::string level_key = "Level" + attribute, experience_key = "Exp" + attribute;
    int level = owned.value(level_key, 1), cap = data.ships["Rules"]["AttributeLevelsPerTier"].get<int>() *
                                                     std::max(1, ship_type()["Tier"].get<int>()) +
                                                 1;
    if (level >= cap)
        return;
    std::int64_t experience = amount + owned.value(experience_key, 0);
    bool raised = false;
    while (level < cap && experience >= data.experience_next(level)) {
        experience -= data.experience_next(level);
        ++level;
        raised = true;
    }
    if (level >= cap)
        experience = 0;
    owned[level_key] = level;
    owned[experience_key] = std::min<std::int64_t>(2147483647, experience);
    dirty = true;
    if (!raised) {
        if (data.packets.has(experience_key))
            send(data.packets.view_item(11, 1, Json{{experience_key, owned[experience_key]}}, true));
        return;
    }
    std::string label = attribute == "Move"    ? "Maneuverability"
                        : attribute == "Fight" ? "Weapon"
                                               : "Structure";
    send(protocol::system_message("Your ship's " + label + " reached level " + std::to_string(level) + ".",
                                  3));
    ship_views();
    if (sea)
        send(data.packets.properties(1, ship_properties()));
    refresh_stats();
}
} // namespace vco::game
