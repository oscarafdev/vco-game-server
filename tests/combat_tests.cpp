#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void combat_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    // Deterministic rolls in this fixture only. Shipped combat rules remain untouched.
    data.rules["Combat"]["HitFloorPercent"] = 100;
    data.rules["Combat"]["DamageSpreadPercent"] = 0;
    data.ships["Rules"]["WearChance"] = 1.0;
    auto record = data.character_defaults;
    record["Name"] = "CppCombat";
    record["Scene"] = 1024002;
    record["Position"] = {18, .1f, 6};
    record["Money"] = 1000;
    record["Quests"] = Json::array({{{"Id", 62401}, {"Count", 0}, {"Date", "2026-11-21"}}});
    auto player = std::make_shared<Player>(data, "combat");
    player->object = 1001;
    player->document = {{"Characters", Json::array({record})}};
    player->begin();
    data.world->join(player);
    player->inventory_command({"Select", "1", "2", "1"});
    player->height = .1f;
    auto &crab = *data.world->definition(200);
    auto &state = data.world->monster(crab);
    player->motion = {1000, 1000, 1000, 1000, 4};
    player->combat_target = 200;
    player->attack(crab, state);
    check(state.hp == 20, "Authoritative attack refuses a distant target even when called directly");
    player->motion = {18, 6, 18, 6, 4};
    player->output.clear();
    player->start_attack(200);
    check(state.hp == 16, "Original starter sword deals four damage with deterministic spread");
    auto next = player->next_attack;
    for (int i = 0; i < 10; ++i)
        player->start_attack(200);
    check(state.hp == 16 && player->next_attack == next,
          "Repeated target clicks cannot reset or bypass attack cooldown");
    bool stopped = false, animated = false;
    for (auto &packet : player->output) {
        auto id = protocol::Reader(packet).u16();
        if (id == 0x2b)
            stopped = true;
        if (id == 0x12 && protocol::Reader(packet).seek(6).u16() == data.action("307", 80))
            animated = stopped;
    }
    check(animated, "Attack sends native stop/facing before the original strike action");
    int swings = 1;
    while (!state.dead && swings < 20) {
        player->next_attack = Clock::now() - std::chrono::seconds(1);
        player->tick_interaction();
        ++swings;
    }
    check(state.dead && swings == 5 && player->combat_target == 0,
          "One selected target continues attacking until defeated");
    auto &c = player->character();
    check(c["Money"] == 1008 && Items(data, c).owned("IDName00004658") == 1 && c["Quests"][0]["Count"] == 1,
          "Original crab reward grants silver, pincer loot and bring-objective progress once");
    check(
        c["SkillExperience"]["SKILL_SWORD"] == 200 && c["SkillExperience"]["SKILL_HAND"] == 160 &&
            c["Bags"]["4"]["1"]["WearLoss"] == 5,
        "Combat awards original damage experience and bare-hand share while wearing the same gear instance");
    player->start_attack(200);
    check(c["Money"] == 1008 && Items(data, c).owned("IDName00004658") == 1,
          "Dead targets cannot grant duplicate rewards");
    auto saved = Json::parse(player->document.dump());
    Player restored(data, "combat-reconnect");
    restored.document = saved;
    restored.begin();
    check(restored.character()["Money"] == 1008 &&
              Items(data, restored.character()).owned("IDName00004658") == 1 &&
              restored.character()["SkillExperience"]["SKILL_SWORD"] == 200,
          "Combat reward, loot and experience survive actor reconstruction");
    auto &other = *data.world->definition(201);
    auto &attacker = data.world->monster(other);
    float x = other["X"], z = other["Z"];
    player->motion = {x, z, x, z, 4};
    player->properties["HP"] = 2;
    c["Reputation"] = 1000;
    player->take_monster_hit(other, attacker);
    auto at = player->motion.now();
    check(c["Reputation"] == 990 && player->properties["HP"] == player->properties["MaxHP"] &&
              std::abs(at.x - 45.4f) < .01f && std::abs(at.z + 16.2f) < .01f,
          "Knockout applies original reputation penalty and returns to the saved home-port arrival");
    state.respawn = Clock::now() - std::chrono::seconds(1);
    data.world->tick();
    check(!state.dead && state.hp == 20, "Original respawn resets the shared monster state");
    data.world->leave(player->session);
    std::cout << "PASS land combat range, continuous strikes/cooldown/animation, durability, original "
                 "rewards/XP/quest progress, knockout and respawn\n";
}
