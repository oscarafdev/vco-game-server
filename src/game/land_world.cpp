#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
const Json *World::definition(int id) const {
    for (auto &definition : data_.monsters)
        if (definition["Id"] == id)
            return &definition;
    return nullptr;
}
Monster &World::monster(const Json &definition) {
    int id = definition["Id"];
    auto [found, inserted] = monsters_.try_emplace(id);
    if (inserted) {
        found->second.hp = definition["Hp"];
        found->second.x = definition["X"];
        found->second.y = definition["Y"];
        found->second.z = definition["Z"];
    }
    return found->second;
}
void World::join(const std::shared_ptr<Player> &player) {
    players_[player->session] = player;
    arrive(*player);
}
void World::leave(const std::string &session, bool announce) {
    if (auto found = players_.find(session); found != players_.end())
        if (auto player = found->second.lock()) {
            player->cancel_trade();
            player->stop_stall();
            player->close_booth();
            player->trade.requested.reset();
            data_.sea_world->forget(*player);
            if (announce)
                depart(*player);
        }
    players_.erase(session);
    scene_members_.erase(session);
    for (auto &[id, state] : monsters_) {
        (void)id;
        if (state.target == session)
            state.target.clear();
    }
}
void World::emit(int scene, const Bytes &packet, const Player *exclude) {
    std::vector<std::string> expired;
    for (auto &sid : scene_members_.members(scene)) {
        auto player = this->player(sid);
        if (!player) {
            expired.push_back(sid);
            continue;
        }
        if (player.get() != exclude && player->scene == scene && !player->leaving)
            player->send(packet);
    }
    for (auto &sid : expired) {
        players_.erase(sid);
        scene_members_.erase(sid);
    }
}
void World::show(Player &player) {
    for (auto &definition : data_.monsters)
        if (definition["Scene"] == player.scene && !monster(definition).dead)
            show(player, definition);
}
void World::show(Player &player, const Json &definition) {
    auto &state = monster(definition);
    int id = definition["Id"], model = definition["Model"];
    Json properties = {{"Name", definition["Name"]},
                       {"Model", model},
                       {"Photo", model},
                       {"SelectState", 1},
                       {"ActionSet", 0},
                       {"CollideRadius", .5f},
                       {"HP", state.hp},
                       {"MaxHP", definition["Hp"]},
                       {"RatioHP", 100 * state.hp / std::max(1, definition["Hp"].get<int>())},
                       {"RatioSP", 100},
                       {"Level", definition["Level"]}};
    player.send(protocol::Writer(7).u32(id).u32(0).u8(3).u32(model).data);
    player.send(data_.packets.properties(id, properties));
    player.send(protocol::place(
        id, state.x, state.y, state.z, state.motion ? state.motion->destination_x : state.x,
        state.motion ? state.motion->destination_z : state.z, state.motion ? state.motion->speed : 0,
        state.motion ? state.motion->heading_now() : 0, state.motion ? state.motion->heading_now() : 0));
    player.send(protocol::Writer(0x27).u32(id).u8(1).data);
}
void World::provoke(const Json &definition, Player &attacker) {
    auto &state = monster(definition);
    if (state.dead || state.fled)
        return;
    if (state.target.empty()) {
        state.next_attack =
            Clock::now() +
            std::chrono::milliseconds(data_.rules["Combat"]["MonsterAttackMilliseconds"].get<int>() / 2);
        state.target = attacker.session;
    }
}
void World::schedule_respawn(const Json &definition) {
    monster(definition).respawn =
        Clock::now() + std::chrono::seconds(data_.config["World"]["RespawnSeconds"].get<int>());
}
void World::tick() {
    data_.sea_world->tick();
    tick_movement();
    auto now = Clock::now();
    for (auto &[id, state] : monsters_)
        for (auto it = state.visual_states.begin(); it != state.visual_states.end();)
            if (now >= it->second) {
                emit((*definition(id))["Scene"], data_.packets.properties(id, Json{{it->first, 0}}));
                it = state.visual_states.erase(it);
            } else
                ++it;
    for (auto &[id, state] : monsters_)
        if (state.dead && now >= state.respawn) {
            auto &d = *definition(id);
            state = Monster{};
            state.hp = d["Hp"];
            state.x = d["X"];
            state.y = d["Y"];
            state.z = d["Z"];
            for (auto &[sid, weak] : players_) {
                (void)sid;
                if (auto player = weak.lock(); player && player->scene == d["Scene"])
                    show(*player, d);
            }
        }
    if (now < next_second_)
        return;
    next_second_ = now + std::chrono::seconds(1);
    ++tick_;
    int hour = data_.time_state(0)["Hour"];
    if (hour_ != -1 && hour != hour_)
        for (auto &[sid, weak] : players_) {
            (void)sid;
            if (auto player = weak.lock())
                player->scene_state();
        }
    hour_ = hour;
    auto &rules = data_.rules["Combat"];
    runtime::SpatialIndex nearby(std::max(1.f, rules["AggroRadius"].get<float>()));
    for (auto &p : players())
        if (!p->sea) {
            auto at = p->motion.now();
            nearby.upsert(p->session, {p->scene, at.x, at.z});
        }
    for (auto &d : data_.monsters) {
        int id = d["Id"], scene = d["Scene"];
        if (!d["Aggressive"].get<bool>() && !monsters_.contains(id))
            continue;
        auto &state = monster(d);
        if (state.dead)
            continue;
        std::vector<std::shared_ptr<Player>> candidates;
        for (auto &sid : nearby.candidates(
                 scene, state.x, state.z,
                 std::max(rules["MonsterReach"].get<float>(), rules["AggroRadius"].get<float>()))) {
            if (auto p = player(sid); p && !p->sea && !p->leaving && p->fault.empty() && p->scene == scene &&
                                      p->properties.value("HP", 0) > 0)
                candidates.push_back(p);
        }
        if (candidates.empty())
            continue;
        auto apart = [&](const auto &p) {
            auto at = nearby.position(p->session);
            return std::hypot(state.x - at.x, state.z - at.z);
        };
        std::shared_ptr<Player> target;
        for (auto &p : candidates)
            if (p->session == state.target && apart(p) <= rules["MonsterReach"].get<float>())
                target = p;
        if (!target)
            state.target.clear();
        if (!target && d["Aggressive"].get<bool>() && !state.fled) {
            float nearest = std::numeric_limits<float>::infinity();
            for (auto &p : candidates)
                if (apart(p) <= rules["AggroRadius"].get<float>() && apart(p) < nearest) {
                    target = p;
                    nearest = apart(p);
                }
            if (target) {
                state.target = target->session;
                state.next_attack =
                    now + std::chrono::milliseconds(rules["MonsterAttackMilliseconds"].get<int>() / 2);
            }
        }
        if (!target)
            continue;
        if (d["Flees"].get<bool>() && !state.fled &&
            100 * state.hp < d["Hp"].get<int>() * rules["FleeHpPercent"].get<int>()) {
            auto at = target->motion.now();
            float dx = state.x - at.x, dz = state.z - at.z, length = std::max(.1f, std::hypot(dx, dz)),
                  distance = rules["FleeDistance"];
            state.target.clear();
            walk(d, state, {state.x + dx / length * distance, state.z + dz / length * distance}, true);
            continue;
        }
        if (now >= state.next_attack && !target->busy) {
            state.next_attack =
                now + std::chrono::milliseconds(std::max(500, rules["MonsterAttackMilliseconds"].get<int>()));
            try {
                target->take_monster_hit(d, state);
            } catch (const std::exception &error) {
                // The owning actor is retired before any partial mutation can be committed.
                target->fault = error.what();
                state.target.clear();
            }
        }
    }
    if (tick_ % std::max(1, data_.rules["Character"]["RegenerationSeconds"].get<int>()) == 0)
        recover();
}
void World::recover() {
    for (auto &[id, state] : monsters_) {
        auto &d = *definition(id);
        auto target = players_.find(state.target);
        if (target == players_.end() || target->second.expired() ||
            target->second.lock()->scene != d["Scene"])
            state.target.clear();
        int maximum = d["Hp"];
        if (state.dead || !state.target.empty() || state.hp >= maximum)
            continue;
        state.hp = std::min(maximum, state.hp + std::max(1, maximum / 10));
        emit(d["Scene"], data_.packets.properties(
                             id, Json{{"HP", state.hp}, {"RatioHP", 100 * state.hp / std::max(1, maximum)}}));
        if (state.fled && state.hp >= maximum)
            walk(d, state, {d["X"], d["Z"]}, false);
    }
}
} // namespace vco::game
