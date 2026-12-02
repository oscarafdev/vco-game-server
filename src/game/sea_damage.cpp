#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void SeaWorld::land_volley(int id, int scene, int shell, int balls, int hits, VolleyDamage damage, float x,
                           float z, std::weak_ptr<Player> attacker) {
    auto ship = find(id, scene);
    if (!ship || ship->dead)
        return;
    auto &d = ship->definition;
    float fraction = balls <= 0 ? 0 : std::clamp((hits + .5f) / balls, 0.f, 1.f);
    data_.world->emit(scene, protocol::volley(id, shell, balls, fraction, x, z,
                                              hits > 0 ? damage_text(damage.hull) : "Miss", 0xffff00));
    if (hits <= 0)
        return;
    auto owner = attacker.lock();
    if (owner && (owner->leaving || !owner->fault.empty()))
        owner.reset();
    int counted =
        std::min(damage.hull, std::max(0, ship->hull)) + std::min(damage.sail, std::max(0, ship->sail));
    if (owner)
        owner->gain_skill("SKILL_SEABATTLE",
                          std::int64_t(counted) *
                              data_.rules["Skills"]["SeaBattleExperiencePerDamage"].get<int>());
    ship->hull -= damage.hull;
    ship->sail = std::max(0, ship->sail - damage.sail);
    ship->sailors = std::max(0, ship->sailors - damage.sailors);
    if (ship->hull > 0 && ship->sailors > 0) {
        auto ratio = [](int value, int maximum) {
            return std::clamp(100 * value / std::max(1, maximum), 0, 100);
        };
        data_.world->emit(
            scene, data_.packets.properties(
                       id, data_.packets.known(Json{{"RatioShipHP", ratio(ship->hull, d["Hull"])},
                                                    {"RatioHP", ratio(ship->hull, d["Hull"])},
                                                    {"RatioSailHP", ratio(ship->sail, d["Sail"])},
                                                    {"RatioSailorHP", ratio(ship->sailors, d["Sailors"])}})));
        return;
    }
    sink(*ship);
    if (!owner)
        return;
    bool practice =
        std::any_of(data_.prologue["PracticeShips"].begin(), data_.prologue["PracticeShips"].end(),
                    [&](const Json &entry) { return entry["Id"] == id; });
    if (practice) {
        owner->send(protocol::system_message(data_.text(
            "prologue.practiceShipSunk", "You sank the practice ship. You can continue to the high seas.")));
        owner->dirty = true;
        return;
    }
    auto &c = owner->character();
    c["ShipsSunk"] = c.value("ShipsSunk", 0) + 1;
    c["Money"] = std::min<std::int64_t>(data_.rules["Economy"]["SilverCap"].get<std::int64_t>(),
                                        std::int64_t(c.value("Money", 0)) + d["Gold"].get<int>());
    owner->set("Money", c["Money"]);
    owner->send(protocol::system_message("You sank the " + d["Name"].get<std::string>() + " and salvaged " +
                                         std::to_string(d["Gold"].get<int>()) + " silver coins."));
    int reputation =
        d["Reputation"].get<int>() > 0
            ? d["Reputation"].get<int>()
            : data_.rules["Economy"]["PirateReputationPerLevel"].get<int>() * d["Level"].get<int>();
    if (reputation > 0) {
        c["Reputation"] =
            std::min<std::int64_t>(2147483647, std::int64_t(c.value("Reputation", 0)) + reputation);
        owner->set("Credit", c["Reputation"]);
        owner->send(protocol::system_message("Your reputation rises by " + std::to_string(reputation) + "."));
    }
    owner->count_kill(0, d["Name"]);
    owner->dirty = true;
}
void Player::ship_hull(int value) {
    character()["ShipHull"] = std::clamp(value, 0, ship_max("Hull"));
    if (sea) {
        Json update = data.packets.known(
            Json{{"RatioShipHP", 100 * character()["ShipHull"].get<int>() / std::max(1, ship_max("Hull"))}});
        send(data.packets.properties(1, update));
        data.world->emit(scene, data.packets.properties(object, update), this);
    }
    ship_views();
    dirty = true;
}
void Player::ship_sail(int value) {
    character()["ShipSail"] = std::clamp(value, 0, ship_max("Sail"));
    if (sea) {
        Json update = data.packets.known(
            Json{{"RatioSailHP", 100 * character()["ShipSail"].get<int>() / std::max(1, ship_max("Sail"))}});
        send(data.packets.properties(1, update));
        data.world->emit(scene, data.packets.properties(object, update), this);
        reissue_ship_move();
    }
    ship_views();
    dirty = true;
}
void Player::sailors(int healthy, int wounded) {
    wounded = std::clamp(wounded, 0, ship_max("Sailors"));
    healthy = std::clamp(healthy, 0, ship_max("Sailors") - wounded);
    character()["Sailors"] = healthy;
    character()["SailorsWounded"] = wounded;
    set("NumSailor", healthy);
    set("NumSailorBad", wounded);
    ship_views();
    refresh_supplies();
    dirty = true;
    if (sea) {
        auto ratio =
            data.packets.known(Json{{"RatioSailorHP", 100 * healthy / std::max(1, healthy + wounded)}});
        send(data.packets.properties(1, ratio));
        data.world->emit(scene, data.packets.properties(object, ratio), this);
        reissue_ship_move();
    }
}
} // namespace vco::game
