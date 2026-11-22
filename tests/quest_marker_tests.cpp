#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "table_client_fixture.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void quest_marker_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    auto quest = std::find_if(data.quests.begin(), data.quests.end(),
                              [](const Json &entry) { return entry.at("Id") == 62405; });
    check(quest != data.quests.end(), "Original marker prerequisite fixture quest exists");
    quest->at("Prerequisite") = 44;
    auto record = data.character_defaults;
    record["Name"] = "MarkerFixture";
    record["Scene"] = 1024001;
    record["Position"] = {42, 0, -76};
    record["RulesVersion"] = 1;
    record["Items"] = Json::object();
    record["Bags"] = Json::object();
    Player p(data, "marker-session");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    TableClientFixture client;
    client.consume(p);
    auto available = [&](Player &actor, TableClientFixture &receiver) {
        actor.quest_state();
        receiver.consume(actor);
        std::set<int> result;
        for (auto &row : receiver.rows("ints"))
            result.insert(row.at(0).get<int>());
        return result;
    };
    auto offered = available(p, client);
    check(offered.contains(44) && !offered.contains(62405),
          "Original native quest markers follow prerequisites");
    p.character()["Quests"].push_back({{"Id", 44}, {"Count", 0}});
    offered = available(p, client);
    check(!offered.contains(44) && !offered.contains(62405),
          "Accepted quest stops advertising its giver without unlocking successor");
    p.character()["Quests"] = Json::array();
    p.character()["CompletedQuests"].push_back({{"Id", 44}, {"Count", 1}});
    offered = available(p, client);
    check(!offered.contains(44) && offered.contains(62405),
          "Completion unlocks original successor marker and removes completed offer");
    p.checkpoint();
    Player reconnect(data, "marker-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    TableClientFixture restored;
    restored.consume(reconnect);
    check(available(reconnect, restored) == offered,
          "Original marker table reconstructs from saved progress after real SQLite reconnect");
    std::cout << "PASS original quest markers over native wire: prerequisites, acceptance, completion and "
                 "SQLite reconnect\n";
}
