#pragma once
#include "vco/game/motion.hpp"
#include "vco/game/navigation.hpp"
#include "vco/runtime/interest_index.hpp"
#include <deque>
#include <map>
namespace vco::game {
struct Player;
struct Monster {
    int hp = 0;
    float x = 0, y = 0, z = 0;
    bool dead = false, fled = false;
    std::string target;
    std::optional<Motion> motion;
    std::deque<Point> route;
    Clock::time_point next_attack{}, respawn{};
    std::map<std::string, std::pair<int, Clock::time_point>> weakened;
    std::map<std::string, Clock::time_point> visual_states;
    int weakened_by(const std::string &name) const;
};
// One zone owns this simulation and its entity components. No storage worker accesses it.
class World {
    Data &data_;
    std::map<int, Monster> monsters_;
    std::map<std::string, std::weak_ptr<Player>> players_;
    runtime::SceneIndex scene_members_;
    Clock::time_point next_second_ = Clock::now();
    int tick_ = 0;
    int hour_ = -1;
    void walk(const Json &definition, Monster &state, Point target, bool fled);
    void next_segment(const Json &definition, Monster &state);
    void update_position(const Json &definition, Monster &state);
    void tick_movement();
    void recover();

  public:
    explicit World(Data &data) : data_(data) {}
    const Json *definition(int id) const;
    Monster &monster(const Json &definition);
    void join(const std::shared_ptr<Player> &player);
    std::shared_ptr<Player> player(const std::string &session) const;
    std::shared_ptr<Player> by_object(int object) const;
    std::shared_ptr<Player> by_name(const std::string &name) const;
    std::vector<std::shared_ptr<Player>> players() const;
    std::vector<std::shared_ptr<Player>> players(int scene) const;
    std::vector<std::shared_ptr<Player>> sailors(int scene) const;
    void arrive(Player &player);
    void depart(Player &player);
    void show_player(Player &player, Player &viewer);
    void leave(const std::string &session, bool announce = true);
    void emit(int scene, const Bytes &packet, const Player *exclude = nullptr);
    void show(Player &player);
    void show(Player &player, const Json &definition);
    void tick();
    void provoke(const Json &definition, Player &attacker);
    void stop(const Json &definition, Monster &state);
    void schedule_respawn(const Json &definition);
};
int reduced(int value, int percent);
std::string damage_text(int amount);
int damage(Data &data, int attack, int defence, int percent = 100);
bool hits(Data &data, int hit, int dodge);
} // namespace vco::game
