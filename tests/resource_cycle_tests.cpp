#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/world.hpp"
#include "work_fixture.hpp"
#include <thread>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void resource_cycle_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "ResourceFixture";
    record["Scene"] = 1024002;
    record["Position"] = {10, .19f, -14};
    record["RulesVersion"] = 1;
    record["Items"] = Json::object();
    record["Bags"] = Json::object();
    record["LearnedSkills"] = {{"SKILL_PLANTING", 1}, {"SKILL_ALCHEMY", 1}};
    record["Prologue"] = {{"Step", "Completed"}};
    Player p(data, "resource-cycle");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    Items items(data, p.character());
    auto &node = data.resources["Nodes"][0];
    auto x = node["X"].get<float>(), z = node["Z"].get<float>();
    p.motion = {x, z, x, z, 4};
    p.search_resources();
    check(!p.work && items.owned("IDName00000255") == 0,
          "Gathering without its original tool yields no resources");
    check(items.give(p.product(node["Tool"], 1), 3), "Gathering tool fits");
    p.use_item(1);
    check(items.slots(3)["1"]["Amount"] == 1, "Right-clicking a tool does not consume it");
    p.skill_level("SKILL_PLANTING", 0);
    p.search_resources();
    check(!p.work, "Gathering requires its original skill");
    p.skill_level("SKILL_PLANTING", 1);
    p.harvest(node);
    check(p.work.has_value(), "Valid gathering starts");
    p.start_attack(200);
    check(!p.work && items.owned("IDName00000255") == 0,
          "Starting combat cancels gathering before awarding materials");
    p.cancel_interaction();
    p.stop();
    p.motion = {x + node["Reach"].get<float>() + 1, z, x + node["Reach"].get<float>() + 1, z, 4};
    p.search_resources();
    check(!p.work, "Remote searching cannot gather");
    p.motion = {x, z, x, z, 4};
    p.harvest(node);
    p.move_to({{x, z}});
    check(!p.work && items.owned("IDName00000255") == 0, "Movement cancels gathering without reward");
    p.stop();
    p.harvest(node);
    check(p.work.has_value(), "Gathering restarts after cancellation");
    auto deadline = p.work->finish;
    p.search_resources();
    p.tick_work();
    check(p.work && p.work->finish == deadline && items.owned("IDName00000255") == 0,
          "Repeated inputs cannot restart or complete work before its deadline");
    finish_work(p);
    p.tick_work();
    check(items.owned("IDName00000255") == 2, "Repeated completion ticks grant only one harvest");
    for (auto it = items.slots(3).begin(); it != items.slots(3).end(); ++it)
        if (it.value()["Name"] == "IDName00000255") {
            p.use_item(std::stoi(it.key()));
            break;
        }
    check(items.owned("IDName00000255") == 2, "Raw sage cannot be consumed directly");
    auto gathered = restart_database(p.document);
    check(gathered["Characters"][0]["Items"] == items.slots(3),
          "Completed harvest enters the persisted account snapshot");
    for (int i = 1; i <= 18; ++i)
        if (!items.slots(3).contains(std::to_string(i)))
            items.slots(3)[std::to_string(i)] = {{"Name", "FILLER_" + std::to_string(i)}, {"Amount", 1}};
    p.craft("IDName00003637");
    check(p.work.has_value(), "Recipe may use the slot freed by consumed sage in a full bag");
    p.cancel_work();
    p.tick_work();
    check(items.owned("IDName00000255") == 2 && items.owned("IDName00003637") == 0,
          "Cancelled potion preserves its materials");
    p.craft("IDName00003637");
    finish_work(p);
    p.tick_work();
    check(items.owned("IDName00000255") == 0 && items.owned("IDName00003637") == 1,
          "Two sage make one potion in the full bag");
    p.craft("IDName00003637");
    check(!p.work && items.owned("IDName00003637") == 1, "Missing materials cannot duplicate potion");
    p.properties["HP"] = p.properties["MaxHP"].get<int>() - 20;
    int hp = p.properties["HP"];
    for (auto it = items.slots(3).begin(); it != items.slots(3).end(); ++it)
        if (it.value()["Name"] == "IDName00003637") {
            p.use_item(std::stoi(it.key()));
            break;
        }
    p.last_second -= std::chrono::seconds(2);
    p.tick_second();
    check(items.owned("IDName00003637") == 0 && p.properties["HP"].get<int>() > hp,
          "Crafted potion is usable, restores actual health and consumes one unit");
    Player reconnect(data, "resource-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    Items restored(data, reconnect.character());
    check(restored.owned("IDName00000255") == 0 && restored.owned("IDName00003637") == 0,
          "Consumed material and potion remain consumed after database reconnect");
    for (int i = 1; i <= 18; ++i)
        if (!restored.slots(3).contains(std::to_string(i)))
            restored.slots(3)[std::to_string(i)] = {{"Name", "FULL_" + std::to_string(i)}, {"Amount", 1}};
    reconnect.motion = {x, z, x, z, 4};
    reconnect.harvest(node);
    check(!reconnect.work && restored.owned("IDName00000255") == 0,
          "Full bag cannot harvest a new material stack");
    // Existing loot rule: preserve rewards which cannot fit, then claim exactly once after reconnect.
    data.rules["Combat"]["HitFloorPercent"] = 100;
    data.rules["Combat"]["DamageSpreadPercent"] = 0;
    auto &crab = *data.world->definition(200);
    auto &state = data.world->monster(crab);
    state.hp = 1;
    reconnect.motion = {state.x, state.z, state.x, state.z, 4};
    reconnect.start_attack(200);
    check(state.dead && reconnect.character()["PendingLoot"]["IDName00004658"] == 1,
          "Full inventory preserves actual crab loot as pending");
    reconnect.start_attack(200);
    check(reconnect.character()["PendingLoot"]["IDName00004658"] == 1,
          "Dead target cannot duplicate pending loot");
    Player claimed(data, "loot-reconnect");
    claimed.document = restart_database(reconnect.document);
    claimed.begin();
    claimed.claim_loot();
    check(claimed.character()["PendingLoot"]["IDName00004658"] == 1,
          "Full inventory after reconnect keeps reward pending");
    Items final_items(data, claimed.character());
    final_items.slots(3).erase("1");
    claimed.claim_loot();
    claimed.claim_loot();
    check(final_items.owned("IDName00004658") == 1 && claimed.character()["PendingLoot"].empty(),
          "Claiming twice delivers one saved drop");
    auto saved = restart_database(claimed.document);
    check(saved["Characters"][0]["PendingLoot"].empty() &&
              saved["Characters"][0]["Items"] == final_items.slots(3),
          "Delivered stack and removed pending reward persist together");
    std::cout << "PASS original resources: reach, skill/tool, time, cancellation, capacity, craft/use, "
                 "pending loot and durable reconnect\n";
}
