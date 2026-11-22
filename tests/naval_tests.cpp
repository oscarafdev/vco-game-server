#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <thread>
namespace {
void check(bool ok, const char *reason) {
    if (!ok)
        throw std::runtime_error(reason);
}
} // namespace
void naval_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    // Deterministic hit rolls and short projectile flight in this fixture only.
    data.sea_data["Rules"]["BaseHitPercent"] = 100;
    data.sea_data["DefaultCannon"]["BallSpeed"] = 1000000;
    for (auto &gun : data.sea_data["Cannons"])
        gun["BallSpeed"] = 1000000;
    auto p = std::make_shared<Player>(data, "naval");
    auto record = data.character_defaults;
    record["Name"] = "CppNaval";
    record["Scene"] = 1024003;
    record["Position"] = {100, 0, 420};
    record["Money"] = 1000;
    record["Reputation"] = 1000;
    record["LastPort"] = 1024002;
    p->document = {{"Characters", Json::array({record})}};
    p->object = 1001;
    p->begin();
    data.world->join(p);
    auto ship = data.sea_world->find(901, p->scene);
    check(ship && ship->hull == 400, "Original coastal pirate is present in shared sea world");
    std::string ball = data.sea_data["DefaultAmmunition"]["Name"];
    auto stock = [&] { return p->character()["Ammunition"][ball].get<int>(); };
    p->motion = {100, 420, 100, 420, 14};
    p->fire_broadside(*ship);
    auto ready = p->sea_ready[1];
    check(stock() == 98 && ship->hull == 400 && ready > Clock::now(),
          "Broadside consumes only its own battery ammunition before delayed impact");
    p->fire_broadside(*ship);
    check(stock() == 98 && p->sea_ready[1] == ready,
          "Repeated naval clicks cannot reset the loaded side cooldown");
    p->motion = {200, 420, 200, 420, 14};
    p->fire_broadside(*ship);
    check(stock() == 96 && p->sea_ready[0] > Clock::now(),
          "Opposite battery retains its independent reload clock");
    auto land = [&] {
        std::this_thread::sleep_for(std::chrono::milliseconds(70));
        data.sea_world->tick();
    };
    land();
    check(ship->hull == 344 && ship->sail == 244,
          "Two source salvos apply original hull and sail coefficients after flight");
    p->sea_ready = {};
    p->motion = {150, 370, 150, 370, 14};
    p->fire_broadside(*ship);
    check(stock() == 96, "Forward bearing is outside the original broadside firing arc");
    p->motion = {0, 420, 0, 420, 14};
    p->fire_broadside(*ship);
    check(stock() == 96, "Exact maximum cannon range refuses a shot without spending ammunition");
    p->motion = {100, 420, 100, 420, 14};
    p->sea_strategy(3, 20);
    p->fire_broadside(*ship);
    check(p->sea_stance == 0 && stock() == 96,
          "Firing cancels Full Speed and requires a new shot without consuming ammunition");
    data.sea_world->land_volley(901, p->scene, 1, 2, 2, {1000, 0, 0}, 100, 420, p);
    check(ship->dead && p->character()["Money"] == 1150 && p->character()["Reputation"] == 1010 &&
              p->character()["ShipsSunk"] == 1,
          "Pirate sinking grants source silver, reputation and counter once");
    data.sea_world->land_volley(901, p->scene, 1, 2, 2, {1000, 0, 0}, 100, 420, p);
    check(p->character()["Money"] == 1150 && p->character()["ShipsSunk"] == 1,
          "Late duplicate impacts cannot reward an already sunk pirate");
    p->lose_ship("Pirate Ship");
    check(p->sea_sunk && !p->character()["ShipRecovery"].is_null() && p->character()["ShipHull"] == 1 &&
              p->character()["CannonsLeft"] == 0 && p->character()["Reputation"] == 1010,
          "Own sinking persists recovery intent before its delayed penalty");
    p->checkpoint();
    auto durable = restart_database(p->document);
    p->leaving = true;
    data.world->leave(p->session);
    Player recovered(data, "naval-reconnect");
    recovered.document = durable;
    recovered.begin();
    check(
        recovered.scene == 1024002 && recovered.character()["ShipRecovery"].is_null() &&
            recovered.character()["Reputation"] == 1000 && recovered.character()["ShipHull"] == 1 &&
            recovered.character()["CannonsRight"] == 0,
        "Database restart during sinking recovers at last port and applies reputation penalty exactly once");
    recovered.complete_ship_recovery();
    Player again(data, "naval-reconnect-again");
    again.document = restart_database(recovered.document);
    again.begin();
    check(again.character()["Reputation"] == 1000 && again.scene == 1024002,
          "Repeated reconnect never reapplies completed ship recovery penalty");
    std::cout << "PASS original broadside arc/range, independent reload, delayed damage, single rewards and "
                 "durable sinking recovery\n";
}
