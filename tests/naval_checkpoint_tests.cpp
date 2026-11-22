#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
#include <thread>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void naval_checkpoint_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP original naval checkpoint checks: coastal scene resources not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "NavalFireFixture";
    record["Scene"] = 1024003;
    record["Position"] = {130, 0, 420};
    record["Money"] = 777;
    record["Sailors"] = 30;
    record["ShipHull"] = 400;
    record["ShipSail"] = 300;
    record["RulesVersion"] = 1;
    record["Ammunition"] = {{"IDName00000333", 3}};
    record["Prologue"] = {{"Step", "Completed"}};
    for (auto &gun : data.sea_data["Cannons"]) {
        gun["ReloadSeconds"] = .5f;
        gun["BallSpeed"] = 1000000;
    }
    data.sea_data["DefaultCannon"]["ReloadSeconds"] = .5f;
    data.sea_data["DefaultCannon"]["BallSpeed"] = 1000000;
    auto p = std::make_shared<Player>(data, "naval-checkpoint");
    p->object = 1001;
    p->document = {{"Characters", Json::array({record})}};
    p->begin();
    data.world->join(p);
    auto target = data.sea_world->find(901, p->scene);
    check(target, "Original target exists");
    auto stock = [&] { return p->character()["Ammunition"]["IDName00000333"].get<int>(); };
    float range = p->cannon()["Range"];
    p->motion = {target->definition["X"].get<float>() - range - 1, 420,
                 target->definition["X"].get<float>() - range - 1, 420, 4};
    p->output.clear();
    p->sea_click(901);
    check(stock() == 3, "Out-of-range native click spends no ammunition");
    p->motion = {130, 420, 130, 420, 4, 900};
    p->sea_click(901);
    check(stock() == 3, "Forward out-of-arc native click spends no ammunition");
    p->motion = {130, 420, 130, 420, 4};
    p->dirty = false;
    p->sea_click(901);
    check(stock() == 1 && p->dirty && target->hull == 400,
          "Two-cannon broadside marks spent ammunition for commit before projectile impact");
    auto launched = restart_database(p->document);
    check(launched["Characters"][0]["Ammunition"]["IDName00000333"] == 1,
          "Pre-impact database snapshot already contains spent balls");
    p->sea_click(901);
    check(stock() == 1, "Native repeated clicks during reload do not launch again");
    std::this_thread::sleep_for(std::chrono::milliseconds(510));
    p->sea_click(901);
    check(stock() == 0, "Reloaded last partial broadside consumes only one remaining ball");
    check(restart_database(p->document)["Characters"][0]["Ammunition"]["IDName00000333"] == 0,
          "Partial salvo depletion persists without waiting for logout");
    p->sea_click(901);
    check(stock() == 0, "Empty battery cannot create negative ammunition");
    int salvos = 0, reloads = 0;
    for (auto &packet : p->output) {
        protocol::Reader reader(packet);
        if (reader.u16() != 0x1b)
            continue;
        reader.seek(10);
        auto text = reader.cstring();
        salvos += text.starts_with("3Dfd ");
        reloads += text == "CannonReload R 500";
    }
    check(salvos == 2 && reloads == 2,
          "Only valid salvos publish native effects and their independent original reload message");
    data.sea_world->forget(*p);
    data.world->leave(p->session);
    Player reload(data, "naval-ammo-reconnect");
    reload.document = restart_database(p->document);
    reload.begin();
    check(reload.character()["Ammunition"]["IDName00000333"] == 0 && reload.character()["Money"] == 777,
          "Reconnect never replenishes checkpointed ammunition or changes money");
    // A deterministic nonfatal incoming volley must preserve hull, sail and crew together.
    record["Name"] = "NavalDamageFixture";
    record["Ammunition"] = {{"IDName00000333", 3}};
    auto victim = std::make_shared<Player>(data, "naval-damage-checkpoint");
    victim->object = 1002;
    victim->document = {{"Characters", Json::array({record})}};
    victim->begin();
    data.world->join(victim);
    auto definition = data.sea_data["Ships"][0];
    definition["Id"] = 99021;
    definition["Scene"] = victim->scene;
    definition["X"] = 150;
    definition["Z"] = 420;
    definition["Cannons"] = 10;
    definition["HitPercent"] = 100;
    SeaShip attacker(definition);
    victim->dirty = false;
    victim->take_sea_volley(attacker);
    std::this_thread::sleep_for(std::chrono::milliseconds(70));
    data.sea_world->tick();
    auto &c = victim->character();
    check(c["ShipHull"].get<int>() > 0 && c["ShipHull"].get<int>() < 400 && c["ShipSail"].get<int>() < 300 &&
              c["SailorsWounded"].get<int>() > 0 && victim->dirty,
          "Nonfatal delayed impact marks hull, sail and wounded crew together for durable commit");
    auto saved = restart_database(victim->document);
    data.sea_world->forget(*victim);
    data.world->leave(victim->session);
    Player damaged(data, "naval-damage-reconnect");
    damaged.document = saved;
    damaged.begin();
    for (auto key : {"ShipHull", "ShipSail", "Sailors", "SailorsWounded"})
        check(damaged.character()[key] == c[key],
              "Reconnect preserves all checkpointed nonfatal damage components");
    std::cout << "PASS original naval firing range/arc, native clicks, reload, partial ammunition, "
                 "pre-impact and nonfatal damage checkpoints with SQLite reconnect\n";
}
