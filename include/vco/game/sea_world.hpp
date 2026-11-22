#pragma once
#include "vco/game/data.hpp"
#include "vco/game/motion.hpp"
#include <functional>
#include <map>
namespace vco::game {
struct Player;
struct VolleyDamage {
    int hull = 0, sail = 0, sailors = 0;
};
struct SeaShip {
    Json definition;
    int hull = 0, sail = 0, sailors = 0;
    bool dead = false, gone = false;
    std::weak_ptr<Player> target;
    Clock::time_point aggro_until{}, next_shot{}, disappear{}, respawn{};
    explicit SeaShip(Json data)
        : definition(std::move(data)), hull(definition["Hull"]), sail(definition["Sail"]),
          sailors(definition["Sailors"]) {}
};
class SeaWorld {
    Data &data_;
    std::map<int, SeaShip> ships_;
    struct Pending {
        Clock::time_point at;
        std::function<void()> effect;
        std::weak_ptr<Player> owner;
    };
    std::vector<Pending> pending_;
    Clock::time_point next_tick_{};

  public:
    explicit SeaWorld(Data &data);
    SeaShip *find(int id, int scene);
    Json cannon(const SeaShip &ship) const;
    void show(Player &player, const SeaShip &ship);
    void show(Player &player);
    void provoke(SeaShip &ship, const std::shared_ptr<Player> &player);
    void forget(const Player &player);
    void sink(SeaShip &ship);
    void later(double seconds, std::function<void()> effect, std::weak_ptr<Player> owner = {});
    void tick();
    void land_volley(int id, int scene, int shell, int balls, int hits, VolleyDamage damage, float x, float z,
                     std::weak_ptr<Player> attacker);
};
double relative_bearing(int heading, float dx, float dz);
int sea_hits(Data &data, int balls, int percent);
VolleyDamage volley_damage(Data &data, int hits, int attack, const Json &ammunition, int hull_armour,
                           int sail_armour, int percent = 100);
} // namespace vco::game
