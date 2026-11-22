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
void hide_delivery_tests() {
    using namespace vco;
    using namespace vco::game;
    const std::string hide = "IDName00004662";
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "HideDeliveryFixture";
    record["Scene"] = 1024001;
    record["Position"] = {42, 23.16f, -76};
    record["RulesVersion"] = 1;
    record["Items"] = Json::object();
    record["Bags"] = Json::object();
    record["Quests"] = Json::array({{{"Id", 15}, {"Count", 1}}, {{"Id", 13}, {"Count", 0}}});
    Player p(data, "hide-delivery");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    auto quest = std::find_if(data.quests.begin(), data.quests.end(),
                              [](const Json &entry) { return entry.at("Id") == 15; });
    check(quest != data.quests.end(), "Original hide-delivery quest exists");
    int recipient = quest->at("ReturnTo"), giver = quest->at("Giver"), gold = quest->at("Gold");
    auto npc = std::find_if(data.npcs.begin(), data.npcs.end(),
                            [&](const Json &entry) { return entry.at("Id") == recipient; });
    check(quest->at("Kind") == "Bring" && quest->at("Item") == hide && quest->at("Count") == 1 &&
              npc != data.npcs.end() && npc->at("Name") == "Mahmoud" && npc->at("Scene") == 1032001,
          "Original delivery requires one actual Worn Hide at Mahmoud in Alexander");
    int money = p.character().at("Money");
    check(p.character().at("Quests")[0].at("Count") == 0,
          "Legacy kill count is reconciled against actual owned hides");
    p.count_kill(220, "Fox");
    p.talk(giver);
    check(p.character().at("Quests")[0].at("Count") == 0 && p.character().at("Money") == money,
          "Fox kill without loot cannot complete or reward delivery");
    p.character()["PendingLoot"][hide] = 2;
    p.claim_loot();
    p.quest_state();
    p.talk(giver);
    Items items(data, p.character());
    check(p.character().at("Quests")[0].at("Count") == 1 && items.owned(hide) == 2 &&
              p.character().at("Money") == money,
          "Athens giver cannot consume hides or pay another NPC's task");
    p.checkpoint();
    Player reconnect(data, "hide-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    Items restored(data, reconnect.character());
    check(reconnect.character().at("Quests")[0].at("Count") == 1 && restored.owned(hide) == 2,
          "Hides and objective count survive real SQLite reconnect");
    reconnect.talk(recipient);
    check(restored.owned(hide) == 2 && reconnect.character().at("Money") == money,
          "Other scene cannot permit remote delivery");
    float x = npc->at("X"), z = npc->at("Z");
    reconnect.travel(npc->at("Scene"), {x + 30, npc->at("Y"), z});
    reconnect.talk(recipient);
    check(restored.owned(hide) == 2 && reconnect.character().at("Money") == money,
          "Distant recipient cannot consume delivery objective");
    reconnect.motion = {x, z, x, z, 4};
    reconnect.talk(recipient);
    check(restored.owned(hide) == 1 && reconnect.character().at("Money") == money + gold &&
              reconnect.character().at("Quests").size() == 1 &&
              reconnect.character().at("Quests")[0].at("Id") == 13,
          "Correct recipient consumes exactly one hide, grants source reward and preserves unrelated quest");
    reconnect.talk(recipient);
    check(restored.owned(hide) == 1 && reconnect.character().at("Money") == money + gold,
          "Repeated dialogue cannot repeat consumption or reward");
    reconnect.checkpoint();
    Player final(data, "hide-final");
    final.document = restart_database(reconnect.document);
    final.begin();
    final.talk(recipient);
    Items final_items(data, final.character());
    check(final_items.owned(hide) == 1 && final.character().at("Money") == money + gold &&
              std::count_if(final.character().at("CompletedQuests").begin(),
                            final.character().at("CompletedQuests").end(),
                            [](const Json &entry) { return entry.at("Id") == 15; }) == 1,
          "One completed hide delivery remains completed across another reconnect");
    std::cout << "PASS original hide delivery: legacy counter, actual item, correct recipient, scene/range, "
                 "one-item consumption, unrelated quest and SQLite reconnect\n";
}
