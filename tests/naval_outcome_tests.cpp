#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <thread>
namespace {
using namespace vco;
using namespace vco::game;
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
Json record(Data &data, const std::string &name) {
    auto c = data.character_defaults;
    c["Name"] = name;
    c["Scene"] = 1024003;
    c["Position"] = {130, 0, 420};
    c["LastPort"] = 1024002;
    c["Money"] = 777;
    c["Reputation"] = 1000;
    c["Sailors"] = 30;
    c["ShipHull"] = 400;
    c["ShipSail"] = 300;
    c["RulesVersion"] = 1;
    c["Ammunition"] = {{"IDName00000333", 10}};
    c["Prologue"] = {{"Step", "Completed"}};
    return c;
}
std::shared_ptr<Player> make(Data &data, const std::string &name, Json character) {
    auto p = std::make_shared<Player>(data, name);
    p->document = {{"Characters", Json::array({character})}};
    p->object = 1000 + data.world->players().size();
    p->begin();
    data.world->join(p);
    return p;
}
void unique_reward(Data &data) {
    auto first = make(data, "NavalWinnerA", record(data, "NavalWinnerA"));
    auto second = make(data, "NavalWinnerB", record(data, "NavalWinnerB"));
    auto ship = data.sea_world->find(901, first->scene);
    check(ship != nullptr, "Original coastal pirate exists");
    ship->hull = 1;
    first->sea_click(901);
    second->sea_click(901);
    check(!ship->dead, "Both lethal projectiles queue before their delayed impacts");
    std::this_thread::sleep_for(std::chrono::milliseconds(70));
    data.sea_world->tick();
    check(ship->dead, "Concurrent queued salvos sink the same live ship");
    data.sea_world->forget(*first);
    data.sea_world->forget(*second);
    first->sea_click(901);
    second->sea_click(901);
    auto &a = first->character(), &b = second->character();
    check(a.at("ShipsSunk").get<int>() + b.at("ShipsSunk").get<int>() == 1,
          "Concurrent lethal impacts record exactly one kill");
    check(a.at("Money").get<int>() + b.at("Money").get<int>() ==
              1554 + ship->definition.at("Gold").get<int>(),
          "Concurrent impacts award original salvage once");
    check(a.at("Reputation").get<int>() + b.at("Reputation").get<int>() ==
              2000 + ship->definition.at("Reputation").get<int>(),
          "Concurrent impacts award original reputation once");
    for (auto &p : {first, second}) {
        check(p->character().at("Ammunition").at("IDName00000333") == 8,
              "Clicking a sunk target cannot spend more ammunition");
        p->checkpoint();
        auto saved = restart_database(p->document);
        Player reconnect(data, p->session + "-reconnect");
        reconnect.document = saved;
        reconnect.begin();
        for (auto &key : {"ShipsSunk", "Money", "Reputation"})
            check(reconnect.character().at(key) == p->character().at(key),
                  "Reconnection preserves naval rewards without repeating them");
        p->leaving = true;
        data.world->leave(p->session);
    }
}
void fatal_volley(Data &data, const std::shared_ptr<Player> &p, int id) {
    auto definition = data.sea_data.at("Ships")[0];
    definition["Id"] = id;
    definition["Scene"] = p->scene;
    definition["X"] = 150;
    definition["Z"] = 420;
    definition["Cannons"] = 1;
    definition["HitPercent"] = 100;
    SeaShip enemy(definition);
    p->take_sea_volley(enemy);
    std::this_thread::sleep_for(std::chrono::milliseconds(70));
    data.sea_world->tick();
    check(p->sea_sunk, "Original incoming volley creates a fatal checkpoint");
}
void recovery(Data &data, bool timed) {
    const std::string name = timed ? "NavalTimedRecovery" : "NavalDefeat";
    auto character = record(data, name);
    character["ShipHull"] = 1;
    auto p = make(data, name, character);
    fatal_volley(data, p, timed ? 99023 : 99022);
    check(p->scene == 1024003 &&
              p->character().at("ShipRecovery") ==
                  Json({{"PortScene", 1024002}, {"ReputationLossPercent", 1}, {"CannonsLost", true}}) &&
              p->character().at("Reputation") == 1000,
          "Fatal checkpoint retains original recovery intent and animation delay before one-percent penalty");
    if (timed) {
        auto deadline = Clock::now() + std::chrono::seconds(5);
        while (p->scene == 1024003 && Clock::now() < deadline) {
            std::this_thread::sleep_for(std::chrono::milliseconds(20));
            data.sea_world->tick();
        }
        check(p->scene == 1024002 && !p->sea && !p->sea_sunk && p->character().at("ShipRecovery").is_null(),
              "Original four-second recovery returns to last port and clears pending state");
    }
    p->checkpoint();
    auto durable = restart_database(p->document);
    p->leaving = true;
    data.world->leave(p->session);
    Player reconnect(data, name + "-reconnect");
    reconnect.document = durable;
    reconnect.begin();
    auto &c = reconnect.character();
    check(reconnect.scene == 1024002 && !reconnect.sea && c.at("Reputation") == 990 &&
              c.at("ShipRecovery").is_null(),
          "Timed or interrupted recovery checkpoints last port and one penalty together");
    check(c.at("ShipHull") == 1 && c.at("CannonsLeft") == 0 && c.at("CannonsRight") == 0,
          "Recovery preserves original wreck durability and lost cannons");
    check(c.at("Ammunition").at("IDName00000333") == 10,
          "Recovery neither confiscates nor replenishes unused ammunition");
    Player again(data, name + "-again");
    again.document = restart_database(reconnect.document);
    again.begin();
    check(again.character().at("Reputation") == 990 && again.scene == 1024002,
          "Second reconnect never repeats the sinking penalty");
}
} // namespace
void naval_outcome_tests() {
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP full naval outcome regression: original coastal scene metadata not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    data.sea_data["Rules"]["BaseHitPercent"] = 100;
    for (auto &gun : data.sea_data["Cannons"])
        gun["BallSpeed"] = 1000000;
    data.sea_data["DefaultCannon"]["BallSpeed"] = 1000000;
    unique_reward(data);
    recovery(data, false);
    recovery(data, true);
    auto character = record(data, "NavalInvalidPort");
    character["ShipRecovery"] = {
        {"PortScene", std::numeric_limits<int>::max()}, {"ReputationLossPercent", 1}, {"CannonsLost", false}};
    Player fallback(data, "invalid-port");
    fallback.document = {{"Characters", Json::array({character})}};
    fallback.begin();
    check(fallback.scene == data.config.at("World").at("StartScene") &&
              fallback.character().at("ShipRecovery").is_null() &&
              fallback.character().at("Reputation") == 990,
          "Unavailable saved recovery port uses original start-scene fallback and finishes once");
    std::cout << "PASS original naval outcomes: concurrent rewards once, original four-second recovery, "
                 "interrupted recovery, fallback port, retained ammunition and one durable penalty\n";
}
