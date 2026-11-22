#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "table_client_fixture.hpp"
#include "vco/game/items.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void quest_journal_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "JournalFixture";
    record["RulesVersion"] = 1;
    record["Scene"] = 1024001;
    record["Position"] = {42, 23.16f, -76};
    record["LearnedSkills"] = {{"SKILL_MINING", 1}, {"SKILL_LUMBER", 1}, {"SKILL_FOUNDRY", 1}};
    record["Quests"] = Json::array({{{"Id", 13}, {"Date", "2026-11-20"}, {"Count", 0}}});
    record["CompletedQuests"] = Json::array({{{"Id", 44}, {"Date", "2026-11-19"}, {"Count", 1}}});
    Player p(data, "journal-session");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    TableClientFixture client;
    client.consume(p);
    auto scene_tables = [&] {
        for (auto &name : {"Skill", "MakingItem"}) {
            auto &rows = client.rows(name);
            std::set<std::string> distinct;
            for (auto &row : rows)
                distinct.insert(row.at(0).get<std::string>());
            check(distinct.size() == rows.size(), "Scene refresh cannot duplicate native skills or recipes");
        }
        check(client.rows("MakingItem").size() == 10, "Original crafting table restores all ten recipes");
        check(client.rows("Skill").size() == 8, "Original journal fixture restores all eight skills");
    };
    client.ids("Task_Accepted", {13});
    client.ids("Task_Record", {13});
    client.ids("Task_Completed", {44});
    scene_tables();
    p.talking = 110;
    p.show_quests(110);
    check(client.consume(p) == 0, "Reviewing NPC offers cannot resend unchanged journal rows");
    p.accept_quest(110, 62405);
    client.consume(p);
    client.ids("Task_Accepted", {13, 62405});
    client.ids("Task_Record", {13, 62405});
    client.ids("Task_Completed", {44});
    p.travel(1024002, {45.4f, 5.09f, -16.2f});
    client.consume(p);
    scene_tables();
    client.ids("Task_Accepted", {13, 62405});
    client.ids("Task_Record", {13, 62405});
    client.ids("Task_Completed", {44});
    p.travel(1024001, {42, 23.16f, -76});
    client.consume(p);
    scene_tables();
    client.ids("Task_Accepted", {13, 62405});
    client.ids("Task_Record", {13, 62405});
    client.ids("Task_Completed", {44});
    auto &quests = p.character()["Quests"];
    std::reverse(quests.begin(), quests.end());
    p.quest_state();
    client.consume(p);
    client.ids("Task_Accepted", {62405, 13});
    client.ids("Task_Record", {62405, 13});
    std::reverse(quests.begin(), quests.end());
    p.quest_state();
    client.consume(p);
    auto approach = [&](int id) {
        auto npc = std::find_if(data.npcs.begin(), data.npcs.end(),
                                [&](const Json &entry) { return entry["Id"] == id; });
        check(npc != data.npcs.end(), "Original quest NPC exists");
        float x = (*npc)["X"], z = (*npc)["Z"];
        p.motion = {x, z, x, z, 4};
        p.talk(id);
    };
    Items items(data, p.character());
    check(items.give(p.product("IDName00003823", 20), 3), "Original mining hand-in ingredients fit");
    approach(111);
    client.consume(p);
    client.ids("Task_Accepted", {62405});
    client.ids("Task_Record", {62405});
    client.ids("Task_Completed", {44, 13});
    check(items.give(p.product("IDName00003480", 1), 3), "Second original quest objective fits");
    p.quest_state();
    client.consume(p);
    check(client.rows("Task_Record").at(0).at(5) == 1,
          "After removing first quest, progress targets the remaining native row");
    p.quest_state();
    check(client.consume(p) == 0, "Repeated progress sync cannot resend an unchanged objective");
    check(items.take_owned("IDName00003480", 1), "Remove only fixture objective");
    p.quest_state();
    client.consume(p);
    check(client.rows("Task_Record").at(0).at(5) == 0,
          "Full sync updates existing objective after inventory loss");
    check(items.give(p.product("IDName00003480", 1), 3), "Restore fixture quest objective");
    p.quest_state();
    client.consume(p);
    approach(110);
    client.consume(p);
    client.ids("Task_Accepted", {});
    client.ids("Task_Record", {});
    client.ids("Task_Completed", {44, 13, 62405});
    p.quest_state();
    check(client.consume(p) == 0, "Repeated sync cannot duplicate completed journal rows");
    p.checkpoint();
    Player reconnect(data, "journal-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    TableClientFixture restored;
    restored.consume(reconnect);
    restored.ids("Task_Accepted", {});
    restored.ids("Task_Record", {});
    restored.ids("Task_Completed", {44, 13, 62405});
    std::cout
        << "PASS original quest journal: unchanged offers, acceptance, scene refresh, reorder, first-row "
           "removal, native objective cells, completion and SQLite reconnect without table clears\n";
}
