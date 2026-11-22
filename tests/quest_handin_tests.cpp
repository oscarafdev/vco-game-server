#include "quest_fixture.hpp"
#include <limits>
namespace {
using namespace vco;
using namespace vco::game;
const std::string antler = "IDName00003480", potion = "IDName00003637", sage = "IDName00000255",
                  claw = "IDName00004658";
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
void delivery() {
    QuestFixture f;
    auto &p = f.player;
    auto &q = f.definition();
    int master = q.at("Giver");
    q["Prerequisite"] = 44;
    p.accept_quest(master, 62405);
    check(p.character().at("Quests").empty(), "Unmet predecessor blocks acceptance");
    p.character()["Quests"].push_back({{"Id", 44}, {"Count", 0}});
    p.accept_quest(master, 62405);
    check(p.character().at("Quests").size() == 1, "An active predecessor cannot unlock a successor");
    p.character()["Quests"] = Json::array();
    p.character()["CompletedQuests"].push_back({{"Id", 44}, {"Count", 1}});
    f.approach(master, 20);
    p.accept_quest(master, 62405);
    check(p.character().at("Quests").empty(), "Forged remote acceptance fails");
    f.approach(master);
    p.accept_quest(master, 62405);
    p.accept_quest(master, 62405);
    check(p.character().at("Quests").size() == 1, "Completed predecessor unlocks one original acceptance");
    p.count_kill(250, "Reindeer");
    p.talk(master);
    check(p.character().at("CompletedQuests").size() == 1,
          "A reindeer kill without the delivery item cannot complete the task");
    p.character()["PendingLoot"][antler] = 1;
    p.claim_loot();
    check(p.character().at("Quests")[0].at("Count") == 1 &&
              f.durable_character().at("Quests")[0].at("Count") == 1,
          "Actual quest loot updates the objective and survives durable checkpoint");
    p.character()["Items"] = Json::object();
    p.quest_state();
    check(p.character().at("Quests")[0].at("Count") == 0 &&
              f.durable_character().at("Quests")[0].at("Count") == 0,
          "Losing actual objective items lowers durable progress without NPC conversation");
    p.talk(master);
    check(p.character().at("Quests").size() == 1, "Stale ready count cannot replace a missing hand-in item");
    f.put(1, antler, 1, 8);
    int money = p.character().at("Money");
    f.approach(master, 20);
    p.talk(master);
    check(f.owned(potion) == 0 && f.owned(antler) == 1,
          "Remote completion cannot consume cargo or grant rewards");
    f.approach(master);
    p.talk(master);
    check(f.owned(potion) == 1 && f.owned(antler) == 0 &&
              p.character().at("Money") == money + q.at("Gold").get<int>(),
          "Nearby hand-in consumes actual cargo and delivers the configured item and money");
    p.talk(master);
    check(f.owned(potion) == 1 && p.character().at("Money") == money + q.at("Gold").get<int>(),
          "Repeated dialogue cannot repeat any reward");
    auto saved = f.durable_character();
    check(saved.at("Quests").empty() &&
              std::count_if(saved.at("CompletedQuests").begin(), saved.at("CompletedQuests").end(),
                            [](const Json &entry) { return entry.at("Id") == 62405; }) == 1,
          "Completion and original item reward are durable together");
    Player reconnect(f.data, "quest-handin-reconnect");
    reconnect.document = {{"Characters", Json::array({saved})}};
    reconnect.begin();
    reconnect.talk(master);
    reconnect.accept_quest(master, 62405);
    check(Items(f.data, reconnect.character()).owned(potion) == 1 &&
              reconnect.character().at("Quests").empty(),
          "Reconnect retains completion and prevents accepting or rewarding it again");
}
void capacity() {
    QuestFixture f;
    auto &p = f.player;
    auto &q = f.definition();
    int master = q.at("Giver");
    q["RewardItems"].push_back({{"Key", sage}, {"Count", 2}});
    p.accept_quest(master, 62405);
    for (int slot = 1; slot <= 18; ++slot)
        f.put(slot, claw, 1);
    f.put(1, antler, 1);
    int money = p.character().at("Money");
    p.talk(master);
    check(f.owned(potion) == 0 && f.owned(antler) == 1 && p.character().at("Money") == money &&
              p.character().at("Quests").size() == 1,
          "One freed slot cannot fit two distinct rewards: no partial consumption, money or items");
    p.character()["Items"].erase("2");
    p.talk(master);
    check(f.owned(antler) == 0 && f.owned(potion) == 1 && f.owned(sage) == 2,
          "Capacity includes the slot freed by consuming the objective");
    auto reset = [&] {
        p.character()["Quests"] = p.character()["CompletedQuests"] = Json::array();
        p.character()["Items"] = Json::object();
        Items(f.data, p.character()).slots(1) = Json::object();
        f.approach(master);
        p.accept_quest(master, 62405);
    };
    reset();
    f.put(1, antler, 1);
    f.put(2, claw, 99);
    p.talk(master);
    check(f.owned(antler) == 1 && f.owned(potion) == 0, "Combined reward weight is checked before any grant");
    p.character()["Items"]["2"]["Amount"] = 1;
    p.talk(master);
    check(f.owned(potion) == 1 && f.owned(sage) == 2, "Blocked hand-in can be retried after freeing weight");
    reset();
    f.put(1, antler, 1);
    f.put(2, potion, std::numeric_limits<int>::max());
    p.talk(master);
    check(f.owned(antler) == 1 &&
              p.character().at("Items").at("2").at("Amount") == std::numeric_limits<int>::max(),
          "Reward stack overflow rejects the entire hand-in");
    reset();
    q["RewardItems"] = Json::array({{{"Key", "IDName00000342"}, {"Count", 2}}});
    f.put(1, antler, 1);
    for (int slot = 1; slot < 18; ++slot)
        f.put(slot, "IDName00000342", 1, 1);
    p.talk(master);
    check(f.owned(antler) == 1, "Two equipment rewards require two separate physical slots");
    Items(f.data, p.character()).slots(1) = Json::object();
    p.talk(master);
    auto &equipment = p.character()["Bags"]["1"];
    std::set<std::string> identities;
    for (auto &item : equipment) {
        check(item.at("Amount") == 1, "Equipment rewards never stack");
        identities.insert(item.at("InstanceId").get<std::string>());
    }
    check(equipment.size() == 2 && identities.size() == 2,
          "Equipment rewards occupy their own bag and retain distinct instance identities");
    reset();
    q["RewardItems"] = Json::array({{{"Key", potion}, {"Count", 1}}});
    f.put(1, claw, 100000, 8);
    f.put(1, antler, 1);
    p.talk(master);
    check(f.owned(potion) == 1,
          "Already overloaded hold cannot block a personal reward that does not increase hold load");
}
} // namespace
void quest_handin_tests() {
    delivery();
    capacity();
    std::cout << "PASS original quest hand-ins: prerequisites, NPC reach, actual loot, cargo, joint reward "
                 "capacity/weight/overflow, individual equipment, one reward and durable reconnect\n";
}
