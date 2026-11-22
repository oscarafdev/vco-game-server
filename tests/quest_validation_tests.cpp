#include "game_fixture.hpp"
#include "vco/game/data.hpp"
#include "vco/game/quest_rules.hpp"
#include <functional>
#include <limits>
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void quest_validation_tests() {
    using namespace vco;
    using namespace vco::game;
    Json requirement = {{"Prerequisite", 44}, {"PrerequisiteAny", {13, 15}}};
    check(!quest_unlocked(requirement, {44}) && quest_unlocked(requirement, {15}),
          "Original alternative prerequisites override the single predecessor");
    Data data(game_fixture_settings());
    auto original = data.quests;
    auto quest = [&](int id) -> Json & {
        return *std::find_if(data.quests.begin(), data.quests.end(),
                             [&](const Json &entry) { return entry.at("Id") == id; });
    };
    auto reject = [&](const std::function<void()> &change) {
        data.quests = original;
        change();
        bool failed = false;
        try {
            validate_quests(data);
        } catch (const std::exception &) {
            failed = true;
        }
        check(failed, "Invalid original quest data must fail before world startup");
    };
    reject([&] {
        quest(44)["Prerequisite"] = 62405;
        quest(62405)["Prerequisite"] = 44;
    });
    reject([&] { quest(62405)["Prerequisite"] = std::numeric_limits<int>::max(); });
    reject([&] { quest(62405)["RewardItems"].push_back({{"Key", "missing-client-item"}, {"Count", 1}}); });
    reject([&] {
        auto duplicate = data.quests.at(0);
        data.quests.push_back(duplicate);
    });
    reject([&] { quest(62405)["Id"] = 0; });
    reject([&] { quest(62405)["Kind"] = "Unknown"; });
    reject([&] { quest(62405)["Count"] = 0; });
    reject([&] { quest(62405)["Gold"] = -1; });
    reject([&] { quest(62405)["Experience"] = -1; });
    reject([&] { quest(62405)["Giver"] = std::numeric_limits<int>::max(); });
    reject([&] { quest(62405)["Target"] = std::numeric_limits<int>::max(); });
    reject([&] { quest(62405)["Item"] = "missing-client-item"; });
    reject([&] { quest(62405)["Prerequisite"] = -1; });
    reject([&] { quest(62405)["PrerequisiteAny"] = {62405}; });
    reject([&] { quest(62405)["RewardItems"][0]["Count"] = 0; });
    data.quests = original;
    quest(62405)["Prerequisite"] = std::numeric_limits<int>::max();
    quest(62405)["PrerequisiteAny"] = {15};
    validate_quests(data);
    check(quest_unlocked(quest(62405), {15}),
          "Unused single prerequisite stays ignored when the original alternative list takes precedence");
    auto copy = quest(62405);
    copy["Kind"] = "Kill";
    check(quest_return_to(copy) == copy.at("Giver") && quest_record_type(copy) == 1,
          "Original computed recipient and objective kind derive from quest type");
    Data fresh(game_fixture_settings());
    for (auto &definition : fresh.quests)
        if (definition.at("Id") == 62405)
            check(definition.at("Prerequisite") == 0,
                  "Mutable quest definitions never leak between independent server contexts");
    std::cout << "PASS original quest data validation: IDs, kinds, source NPC/items/rewards, counts, "
                 "prerequisite alternatives, cycles and independent contexts\n";
}
