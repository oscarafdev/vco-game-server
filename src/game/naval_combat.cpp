#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
Json Player::cannon() const {
    for (auto &entry : data.sea_data["Cannons"])
        if (entry["Name"] == character()["CannonName"])
            return entry;
    return data.sea_data["DefaultCannon"];
}
Json Player::ammunition(int side) const {
    for (auto &entry : data.sea_data["Ammunition"])
        if (entry["Name"] == character()[side == 0 ? "AmmunitionLeft" : "AmmunitionRight"])
            return entry;
    return data.sea_data["DefaultAmmunition"];
}
void Player::sea_notice(const std::string &message) {
    if (Clock::now() < sea_notice_at)
        return;
    sea_notice_at = Clock::now() + std::chrono::milliseconds(2500);
    send(protocol::system_message(message));
}
bool Player::sea_click(int target) {
    if (!sea)
        return false;
    auto ship = data.sea_world->find(target, scene);
    if (!ship)
        return false;
    sea_target = target;
    if (!ship->dead && !ship->gone && !sea_sunk)
        fire_broadside(*ship);
    return true;
}
void Player::fire_broadside(SeaShip &ship) {
    ensure_ship();
    auto &d = ship.definition;
    auto &rules = data.sea_data["Rules"];
    auto at = motion.now();
    float distance = std::hypot(d["X"].get<float>() - at.x, d["Z"].get<float>() - at.z);
    double bearing =
        relative_bearing(motion.heading_now(), d["X"].get<float>() - at.x, d["Z"].get<float>() - at.z);
    int side = bearing >= 0 ? 1 : 0;
    if (Clock::now() < sea_ready[side])
        return;
    if (sea_stance == 3) {
        clear_sea_strategy();
        send(protocol::system_message(
            data.text("naval.fullSpeedCancelled",
                      "No attack is allowed at Full Speed. Full Speed was cancelled."),
            1));
        return;
    }
    auto gun = cannon(), ball = ammunition(side);
    int cannons = character()[side == 0 ? "CannonsLeft" : "CannonsRight"];
    std::string name = character()[side == 0 ? "AmmunitionLeft" : "AmmunitionRight"];
    int stock = character()["Ammunition"].value(name, 0);
    std::string side_name = side == 0 ? "port" : "starboard";
    if (cannons <= 0) {
        sea_notice("You have no cannons on the " + side_name + " side.");
        return;
    }
    if (stock <= 0) {
        sea_notice("You are out of cannonballs.");
        return;
    }
    if (distance >= gun["Range"].get<float>()) {
        sea_notice("The target is out of range.");
        return;
    }
    if (std::abs(side == 0 ? bearing + 900 : bearing - 900) > gun["FireAngle"].get<float>() * 5 + 10) {
        sea_notice("The target is outside the firing arc of your " + side_name + " battery.");
        return;
    }
    int balls = std::min(cannons, stock);
    int chance = std::clamp(rules["BaseHitPercent"].get<int>() +
                                rules["HitPercentPerCannonFightLevel"].get<int>() * unique("US_CANNON") -
                                (sea_stance == 2 ? rules["PursuitHitPenalty"].get<int>() : 0),
                            5, 100);
    int hits = sea_hits(data, balls, chance);
    auto damage = volley_damage(data, hits, gun["Attack"], ball, d["ArmourHull"], d["ArmourSail"],
                                sea_stance == 1 ? rules["GuardDamagePercent"].get<int>() : 100);
    int reload = int(std::max(.5f, gun["ReloadSeconds"].get<float>()) * 1000);
    sea_ready[side] = Clock::now() + std::chrono::milliseconds(reload);
    character()["Ammunition"][name] = stock - balls;
    if (stock <= balls) {
        std::string next;
        for (auto &entry : data.sea_data["Ammunition"])
            if (character()["Ammunition"].value(entry["Name"].get<std::string>(), 0) > 0) {
                next = entry["Name"];
                break;
            }
        character()[side == 0 ? "AmmunitionLeft" : "AmmunitionRight"] = next;
    }
    ship_views();
    dirty = true;
    int seed = 1 + int(data.random_unit() * 29999), shell = ball["ShellType"];
    send(protocol::broadside(1, d["Id"], side, shell, balls, d["X"], d["Z"], rules["BroadsideScatter"],
                             gun["BallSpeed"], seed));
    data.world->emit(scene,
                     protocol::broadside(object, d["Id"], side, shell, balls, d["X"], d["Z"],
                                         rules["BroadsideScatter"], gun["BallSpeed"], seed),
                     this);
    send(protocol::script(std::string("CannonReload ") + (side == 0 ? "L " : "R ") + std::to_string(reload)));
    auto owner = data.world->player(session);
    data.sea_world->provoke(ship, owner);
    std::weak_ptr<Player> weak = owner;
    auto world = data.sea_world.get();
    int id = d["Id"], from_scene = scene;
    data.sea_world->later(
        std::min(4.0, double(distance / std::max(1.f, gun["BallSpeed"].get<float>()))),
        [world, id, from_scene, shell, balls, hits, damage, at, weak] {
            world->land_volley(id, from_scene, shell, balls, hits, damage, at.x, at.z, weak);
        },
        weak);
}
void Player::take_sea_volley(SeaShip &ship) {
    if (!sea || sea_sunk || ship.dead)
        return;
    auto &d = ship.definition;
    auto gun = data.sea_world->cannon(ship), ball = data.sea_data["DefaultAmmunition"];
    for (auto &entry : data.sea_data["Ammunition"])
        if (entry["Name"] == d["Ammunition"])
            ball = entry;
    auto at = motion.now();
    float distance = std::hypot(at.x - d["X"].get<float>(), at.z - d["Z"].get<float>());
    if (distance > gun["Range"].get<float>() * 1.2f)
        return;
    attacked_at = Clock::now();
    int side =
        relative_bearing(d["Heading"], at.x - d["X"].get<float>(), at.z - d["Z"].get<float>()) >= 0 ? 1 : 0;
    int balls = std::max(1, d["Cannons"].get<int>()), hits = sea_hits(data, balls, d["HitPercent"]);
    auto damage = volley_damage(data, hits, gun["Attack"], ball, 0, 0);
    auto &rules = data.sea_data["Rules"];
    int percent = sea_stance == 1   ? rules["GuardHullTakenPercent"].get<int>()
                  : sea_stance == 2 ? rules["PursuitHullTakenPercent"].get<int>()
                                    : 100;
    int hull = damage.hull <= 0 ? 0 : std::max(1, damage.hull * percent / 100);
    int seed = 1 + int(data.random_unit() * 29999), shell = ball["ShellType"];
    send(protocol::broadside(d["Id"], 1, side, shell, balls, at.x, at.z, rules["BroadsideScatter"],
                             gun["BallSpeed"], seed));
    data.world->emit(scene,
                     protocol::broadside(d["Id"], object, side, shell, balls, at.x, at.z,
                                         rules["BroadsideScatter"], gun["BallSpeed"], seed),
                     this);
    std::weak_ptr<Player> weak = data.world->player(session);
    Json definition = d;
    data.sea_world->later(
        std::min(4.0, double(distance / std::max(1.f, gun["BallSpeed"].get<float>()))),
        [weak, definition, shell, balls, hits, damage, hull] {
            auto p = weak.lock();
            if (!p || p->leaving || !p->sea || p->sea_sunk || !p->fault.empty() ||
                p->scene != definition["Scene"])
                return;
            float fraction = balls <= 0 ? 0 : std::clamp((hits + .5f) / balls, 0.f, 1.f);
            auto text = hits > 0 ? damage_text(hull) : "Miss";
            p->send(protocol::volley(1, shell, balls, fraction, definition["X"], definition["Z"], text));
            p->data.world->emit(
                p->scene,
                protocol::volley(p->object, shell, balls, fraction, definition["X"], definition["Z"], text),
                p.get());
            if (hits <= 0)
                return;
            if (damage.sail > 0 && p->character()["ShipSail"].get<int>() > 0)
                p->ship_sail(p->character()["ShipSail"].get<int>() - damage.sail);
            int struck = std::min(damage.sailors, p->character()["Sailors"].get<int>());
            if (struck > 0)
                p->sailors(p->character()["Sailors"].get<int>() - struck,
                           p->character()["SailorsWounded"].get<int>() + struck);
            if (p->character()["ShipHull"].get<int>() - hull > 0 &&
                p->character()["Sailors"].get<int>() > 0) {
                if (hull > 0)
                    p->ship_hull(p->character()["ShipHull"].get<int>() - hull);
                p->dirty = true;
            } else
                p->lose_ship(definition["Name"]);
        },
        weak);
}
} // namespace vco::game
