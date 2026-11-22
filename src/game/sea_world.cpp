#include "vco/game/sea_world.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
std::shared_ptr<Player> World::player(const std::string &session) const {
    auto it = players_.find(session);
    return it == players_.end() ? nullptr : it->second.lock();
}
std::vector<std::shared_ptr<Player>> World::sailors(int scene) const {
    std::vector<std::shared_ptr<Player>> output;
    for (auto &p : players(scene)) {
        if (p->sea)
            output.push_back(p);
    }
    return output;
}
SeaWorld::SeaWorld(Data &data) : data_(data) {
    for (auto &definition : data.sea_data["Ships"])
        ships_.try_emplace(definition["Id"], definition);
    if (data.prologue.value("Enabled", false))
        for (auto &definition : data.prologue["PracticeShips"])
            ships_.try_emplace(definition["Id"], definition);
}
SeaShip *SeaWorld::find(int id, int scene) {
    auto it = ships_.find(id);
    return it != ships_.end() && it->second.definition["Scene"] == scene ? &it->second : nullptr;
}
Json SeaWorld::cannon(const SeaShip &ship) const {
    for (auto &entry : data_.sea_data["Cannons"])
        if (entry["Name"] == ship.definition["Cannon"])
            return entry;
    return data_.sea_data["DefaultCannon"];
}
void SeaWorld::show(Player &player, const SeaShip &ship) {
    auto &d = ship.definition;
    int id = d["Id"], model = d["Model"];
    auto ratio = [](int value, int maximum) {
        return std::clamp(100 * value / std::max(1, maximum), 0, 100);
    };
    Json props = {{"Name", d["Name"]},
                  {"S/Name", d["Name"]},
                  {"Model", model},
                  {"ShipModel", model},
                  {"Level", d["Level"]},
                  {"Dead", ship.dead ? 1 : 0},
                  {"RatioShipHP", ratio(ship.hull, d["Hull"])},
                  {"RatioHP", ratio(ship.hull, d["Hull"])},
                  {"RatioSailHP", ratio(ship.sail, d["Sail"])},
                  {"RatioSailorHP", ratio(ship.sailors, d["Sailors"])},
                  {"S/ModelCannonL", cannon(ship)["Model"]},
                  {"S/ModelCannonR", cannon(ship)["Model"]},
                  {"S/NumCannonL", d["Cannons"]},
                  {"S/NumCannonR", d["Cannons"]},
                  {"S/SailTex", d["SailCloth"]},
                  {"S/Flag", 0},
                  {"S/RandSeed", 1},
                  {"S/Level", 0},
                  {"S/MastFront", 2211101},
                  {"S/MastMiddle", 2211401},
                  {"S/MastBack", 2211101},
                  {"S/ShipDamage", 0},
                  {"S/FishNet", 0},
                  {"SailState", 0},
                  {"MarineStrategy", 0},
                  {"Bumping", 0}};
    player.send(
        protocol::Writer(7).u32(id).u32(0).u8(data_.scene(player.scene).ocean ? 106 : 6).u32(model).data);
    player.send(data_.packets.properties(id, data_.packets.known(props)));
    player.send(protocol::place(id, d["X"], 0, d["Z"], d["X"], d["Z"], 0, d["Heading"]));
    player.send(protocol::Writer(0x27).u32(id).u8(1).data);
}
void SeaWorld::show(Player &player) {
    for (auto &[id, ship] : ships_) {
        (void)id;
        if (ship.definition["Scene"] == player.scene && !ship.gone)
            show(player, ship);
    }
}
void SeaWorld::provoke(SeaShip &ship, const std::shared_ptr<Player> &player) {
    auto now = Clock::now();
    if (ship.target.expired() || ship.aggro_until < now)
        ship.next_shot = now + std::chrono::milliseconds(1500);
    ship.target = player;
    ship.aggro_until = now + std::chrono::seconds(data_.sea_data["Rules"]["AggroSeconds"].get<int>());
}
void SeaWorld::forget(const Player &player) {
    for (auto &[id, ship] : ships_) {
        (void)id;
        if (ship.target.lock().get() == &player)
            ship.target.reset();
    }
}
void SeaWorld::later(double seconds, std::function<void()> effect, std::weak_ptr<Player> owner) {
    pending_.push_back({Clock::now() + std::chrono::milliseconds(int(std::max(.05, seconds) * 1000)),
                        std::move(effect), std::move(owner)});
}
void SeaWorld::sink(SeaShip &ship) {
    if (ship.dead)
        return;
    ship.dead = true;
    ship.hull = 0;
    ship.target.reset();
    int seconds = data_.sea_data["Rules"]["SinkSeconds"];
    ship.disappear = Clock::now() + std::chrono::seconds(seconds);
    ship.respawn = Clock::now() +
                   std::chrono::seconds(std::max(seconds + 2, ship.definition["RespawnSeconds"].get<int>()));
    data_.world->emit(
        ship.definition["Scene"],
        data_.packets.properties(ship.definition["Id"],
                                 data_.packets.known(Json{{"Dead", 1}, {"RatioShipHP", 0}, {"RatioHP", 0}})));
}
void SeaWorld::tick() {
    auto now = Clock::now();
    std::vector<Pending> due;
    for (auto it = pending_.begin(); it != pending_.end();)
        if (now >= it->at) {
            due.push_back(std::move(*it));
            it = pending_.erase(it);
        } else
            ++it;
    for (auto &event : due) {
        auto owner = event.owner.lock();
        if (owner && owner->busy) {
            later(.05, std::move(event.effect), owner);
            continue;
        }
        try {
            event.effect();
        } catch (const std::exception &error) {
            if (owner)
                owner->fault = error.what();
            else
                log("sea", error.what());
        }
    }
    if (now < next_tick_)
        return;
    next_tick_ = now + std::chrono::seconds(1);
    for (auto &[id, ship] : ships_) {
        if (ship.dead) {
            if (!ship.gone && now >= ship.disappear) {
                ship.gone = true;
                data_.world->emit(ship.definition["Scene"], protocol::Writer(8).u32(id).u32(0).data);
            }
            if (now >= ship.respawn) {
                ship = SeaShip(ship.definition);
                for (auto &p : data_.world->sailors(ship.definition["Scene"]))
                    show(*p, ship);
            }
            continue;
        }
        auto target = ship.target.lock();
        if (!target)
            continue;
        if (now > ship.aggro_until || !target->sea || target->leaving || !target->fault.empty() ||
            target->scene != ship.definition["Scene"] || target->sea_sunk) {
            ship.target.reset();
            continue;
        }
        if (target->busy || now < ship.next_shot)
            continue;
        ship.next_shot = now + std::chrono::milliseconds(
                                   int(std::max(1.f, cannon(ship)["ReloadSeconds"].get<float>()) * 1000));
        try {
            target->take_sea_volley(ship);
        } catch (const std::exception &error) {
            target->fault = error.what();
            ship.target.reset();
        }
    }
}
} // namespace vco::game
