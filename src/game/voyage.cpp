#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <cmath>
namespace vco::game {
int Player::supply_cost() const {
    int per = std::max(1, data.sea_data["Rules"]["SailorsPerProvision"].get<int>());
    return std::max(1, (character().value("Sailors", 0) + character().value("SailorsWounded", 0) + per - 1) /
                           per);
}
void Player::refresh_supplies() {
    int sum = Items(data, character()).owned("IDName00004590"), cost = supply_cost();
    int days = sum / (cost * std::max(1, data.sea_data["Rules"]["SupplyTicksPerDay"].get<int>()));
    for (auto [name, value] : std::array<std::pair<const char *, int>, 3>{
             {{"SupplySum", sum}, {"SupplyCost", cost}, {"SupplyDay", days}}})
        if (properties.value(name, -1) != value)
            set(name, value);
    if (sum > 0)
        supplies_warned = false;
}
void Player::tick_voyage() {
    if (sea && character().value("ShipHull", -1) > 0) {
        if (++supply_clock >= std::max(1, data.sea_data["Rules"]["SupplyDaySeconds"].get<int>())) {
            supply_clock = 0;
            Items items(data, character());
            int amount = std::min(supply_cost(), items.owned("IDName00004590"));
            if (amount > 0) {
                auto before = character();
                items.take_owned("IDName00004590", amount);
                sync_inventory(before);
                dirty = true;
            }
            if (items.owned("IDName00004590") == 0 && !supplies_warned) {
                supplies_warned = true;
                send(protocol::system_message(
                    data.text("voyage.outOfProvisions",
                              "Your ship has run out of provisions. Buy more from a Docker."),
                    1));
            }
        }
        auto at = motion.now();
        if (std::abs(at.x - motion.destination_x) >= .01f || std::abs(at.z - motion.destination_z) >= .01f)
            if (++voyage_clock >= std::max(1, data.rules["Skills"]["VoyageExperienceSeconds"].get<int>())) {
                voyage_clock = 0;
                gain_skill("SKILL_NAVIGATE", data.rules["Skills"]["VoyageExperience"]);
                gain_ship("Move", data.rules["Skills"]["ManeuverExperience"]);
            }
    }
    refresh_supplies();
}
} // namespace vco::game
