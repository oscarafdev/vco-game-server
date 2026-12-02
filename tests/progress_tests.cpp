#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void progress_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = game_fixture_settings();
    Data data(config);
    auto record = data.character_defaults;
    record["Name"] = "CppProgress";
    record["Scene"] = 1024999;
    record["Position"] = {302.11f, 3.43f, -63.58f};
    Player player(data, "progress");
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    for (auto key : {"SKILL_MINING", "SKILL_LUMBER", "SKILL_FOUNDRY"})
        player.skill_level(key, 1);
    Items items(data, player.character());
    for (auto name : {"IDName00003397", "IDName00003400"})
        check(items.give(player.product(name, 1), 3), "Gathering tool capacity");
    auto finish = [&] {
        check(player.work.has_value(), "Work started");
        player.work->finish = Clock::now() - std::chrono::seconds(1);
        player.tick_work();
        check(!player.work, "Work completed once");
    };
    auto gather = [&](const std::string &id) {
        for (auto &node : data.resources["Nodes"])
            if (node["Id"] == id) {
                float x = node["X"], z = node["Z"];
                player.motion = {x, z, x, z, 4};
                player.height = node["Y"];
                player.harvest(node);
                return;
            }
        throw std::runtime_error("Missing original resource fixture");
    };
    auto &ore = data.resources["Nodes"][1];
    auto charges = data.resource_stock.remaining(ore, Clock::now());
    gather("athens-impure-mineral");
    player.cancel_work();
    check(data.resource_stock.remaining(ore, Clock::now()) == charges && items.owned("IDName00004591") == 0,
          "Cancelled harvest consumes neither stock nor grants materials");
    gather("athens-impure-mineral");
    finish();
    player.tick_work();
    check(items.owned("IDName00004591") == 6 &&
              data.resource_stock.remaining(ore, Clock::now()) == charges - 1,
          "Harvest grants original amount and consumes one shared charge exactly once");
    player.craft("IDName00003823");
    player.cancel_work();
    check(items.owned("IDName00004591") == 6 && items.owned("IDName00003823") == 0,
          "Cancelled crafting preserves ingredients");
    player.craft("IDName00003823");
    finish();
    check(items.owned("IDName00004591") == 3 && items.owned("IDName00003823") == 1,
          "Original mineral recipe consumes three ore for one pig iron");
    gather("athens-level-one-log");
    finish();
    player.craft("IDName00003846");
    finish();
    player.craft("IDName00000346");
    finish();
    check(items.owned("IDName00003846") == 0 && items.owned("IDName00003823") == 0,
          "Sword consumes both refined materials");
    int sword_slot = 0;
    for (auto it = items.slots(1).begin(); it != items.slots(1).end(); ++it)
        if (it.value()["Name"] == "IDName00000346")
            sword_slot = std::stoi(it.key());
    check(sword_slot > 0, "Crafted sword arrives in equipment bag");
    auto identity = items.slots(1)[std::to_string(sword_slot)]["InstanceId"];
    check(player.inventory_command({"Select", "1", "2", std::to_string(sword_slot)}), "Equip crafted sword");
    check(items.slots(4)["1"]["InstanceId"] == identity, "Crafted item identity survives equipping");
    player.craft("IDName00000346");
    check(!player.work, "Missing materials cannot start a second sword");
    // Move only this test actor to the original mining guild fixture.
    for (auto &npc : data.npcs)
        if (npc["Id"] == 111) {
            player.scene = npc["Scene"];
            float x = npc["X"], z = npc["Z"];
            player.motion = {x, z, x, z, 4};
            player.talking = 111;
        }
    player.character()["Profession"] = "Miner"; // Mining tasks belong to the Miner Guild.
    player.accept_quest(111, 13);
    player.accept_quest(111, 13);
    check(player.character()["Quests"].size() == 1, "A quest cannot be accepted twice");
    check(items.give(player.product("IDName00003823", 20), 3), "Quest materials capacity");
    auto money = player.character()["Money"].get<int>();
    player.quest_state();
    player.talk_quests(111);
    player.talk_quests(111);
    check(player.character()["Quests"].empty() && player.character()["CompletedQuests"].size() == 1 &&
              player.character()["Money"] == money + 700 && items.owned("IDName00003823") == 0 &&
              !player.quest_open(13),
          "Original mining task consumes materials and grants its reward once");
    player.checkpoint();
    {
        Player restored(data, "reconnect");
        restored.document = restart_database(player.document);
        restored.begin();
        check(restored.character()["Bags"]["4"]["1"]["InstanceId"] == identity &&
                  restored.character()["CompletedQuests"].size() == 1 && !restored.quest_open(13) &&
                  restored.character()["Money"] == money + 700,
              "Reconnect after database restart preserves crafted equipment and quest rewards");
    }
    std::cout << "PASS original resource/refinement/sword/equip cycle, cancellation, single rewards and "
                 "durable reconnect\n";
}
