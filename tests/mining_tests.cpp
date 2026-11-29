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
void mining_tests() {
    using namespace vco;
    using namespace vco::game;
    const std::string ore = "IDName00004591", iron = "IDName00003823";
    Data data(game_fixture_settings());
    Player p(data, "mining-session");
    auto record = data.character_defaults;
    record["Name"] = "MiningFixture";
    record["Money"] = 1000;
    record["Scene"] = 1024001;
    record["Position"] = {40, 23.34f, -57};
    record["RulesVersion"] = 1;
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.skill_level("SKILL_MINING", 1);
    p.character()["Items"] = Json::object();
    for (auto &bag : p.character()["Bags"])
        bag = Json::object();
    auto &master = *std::find_if(data.npcs.begin(), data.npcs.end(),
                                 [](const Json &entry) { return entry["Id"] == 111; });
    float mx = master["X"], mz = master["Z"];
    p.motion = {mx, mz, mx, mz, 4};
    p.talking = 111;
    p.character()["Profession"] = "Miner"; // Mining tasks belong to the Miner Guild.
    p.accept_quest(111, 13);
    check(p.character().at("Quests").size() == 1, "Original mining guild quest is accepted");
    auto &node = *std::find_if(data.resources["Nodes"].begin(), data.resources["Nodes"].end(),
                               [](const Json &entry) { return entry["Id"] == "athens-impure-mineral"; });
    p.travel(node["Scene"], {node["X"], node["Y"], node["Z"]});
    Items items(data, p.character());
    p.search_resources();
    check(!p.work && items.owned(ore) == 0, "Mining requires the original pickaxe");
    check(items.give(p.product(node["Tool"], 1), 3), "Mining pickaxe fits original item bag");
    auto finish = [&] {
        check(bool(p.work), "Original timed work started");
        p.work->finish = Clock::now() - std::chrono::seconds(1);
        p.tick_work();
        check(!p.work, "Timed work finishes exactly once");
    };
    for (int i = 0; i < 10; ++i) {
        p.interact(node["ObjectId"]);
        finish();
    }
    check(items.owned(ore) == 60 && !data.resource_stock.available(node, Clock::now()),
          "Ten original harvests yield sixty minerals and exhaust ten charges");
    auto &recipe = *std::find_if(data.recipes.begin(), data.recipes.end(),
                                 [&](const Json &entry) { return entry["Name"] == iron; });
    check(recipe["Category"] == "SKILL_MINING" && recipe["SkillLevel"] == 1 &&
              recipe["Ingredients"].size() == 1 && recipe["Ingredients"][0]["Name"] == ore &&
              recipe["Ingredients"][0]["Amount"] == 3,
          "Original pig iron recipe consumes three minerals at Mining one");
    check(items.take_owned(ore, 60) && items.give(p.product(ore, 1), 3) && items.give(p.product(ore, 59), 8),
          "Mining fixture divides ingredients between personal bag and ship hold");
    p.craft(iron);
    check(bool(p.work), "Mixed-bag ingredients permit smelting");
    p.cancel_work();
    p.tick_work();
    check(items.owned(ore) == 60 && items.owned(iron) == 0,
          "Cancelled smelting preserves every bag and hold ingredient");
    p.craft(iron);
    items.slots(8) = Json::object();
    finish();
    check(items.owned(ore) == 1 && items.owned(iron) == 0,
          "Ingredients are revalidated on completion without partial bag consumption");
    check(items.give(p.product(ore, 59), 8), "Restore only test hold ingredients");
    for (int i = 0; i < 20; ++i) {
        p.craft(iron);
        finish();
    }
    check(items.owned(ore) == 0 && items.owned(iron) == 20,
          "Sixty extracted minerals produce exactly twenty pig irons");
    check(p.character().at("Quests")[0].at("Count") == 20,
          "Native quest journal tracks completed smelting immediately");
    p.checkpoint();
    Player reconnect(data, "mining-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    Items restored(data, reconnect.character());
    check(restored.owned(ore) == 0 && restored.owned(iron) == 20,
          "Real SQLite reconnect preserves crafted metal and consumed minerals");
    reconnect.travel(master["Scene"], {master["X"], master["Y"], master["Z"]});
    reconnect.talk(111);
    check(restored.owned(iron) == 0 && reconnect.character().at("Money") == 1700,
          "Original mining hand-in consumes twenty metal units and grants seven hundred silver");
    reconnect.talk(111);
    check(reconnect.character().at("Money") == 1700,
          "A repeated NPC conversation cannot repeat the mining reward");
    reconnect.checkpoint();
    auto completed = restart_database(reconnect.document).at("Characters")[0];
    check(completed.at("Quests").empty() &&
              std::count_if(completed.at("CompletedQuests").begin(), completed.at("CompletedQuests").end(),
                            [](const Json &entry) { return entry.at("Id") == 13; }) == 1,
          "Only one mining completion is durable");
    std::cout << "PASS original mining cycle: sixty minerals, twenty pig iron, mixed bag/hold, cancellation, "
                 "input revalidation, journal, reconnect and one reward\n";
}
