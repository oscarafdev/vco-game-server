#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include <set>
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void starter_regression_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = game_fixture_settings();
    config["Language"] = "es";
    Data data(config);
    check(data.text("item.healthFull", "fallback") == "Tu salud ya está al máximo.",
          "Original Spanish catalog retains accents");
    check(data.text("missing", "Fallback {0}", {"3"}) == "Fallback 3",
          "Missing localization uses formatted source fallback");
    auto message = protocol::system_message(data.text("item.healthFull", "fallback"));
    check(protocol::Reader(message).seek(3).cstring() == "Tu salud ya está al máximo.",
          "Original native notification carries readable Latin1 text");
    auto skill = data.packets.table_rows("Skill", Json::array({{"SKILL_SWORD", 1, 0, 100, 1}}));
    check(skill.size() == 33 && protocol::Reader(skill).seek(21).u32() == 0 &&
              protocol::Reader(skill).seek(25).u32() == 100,
          "Beta skill experience columns are actual 32-bit numbers");
    auto update = data.packets.table_cell("Skill", 0, 2, 75);
    check(update.size() == 12 && update.at(7) == 2 && protocol::Reader(update).seek(8).u32() == 75,
          "Native skill experience cell update matches numeric schema");
    auto creation_before = data.creation.at("Skills");
    auto equipment = [&](Json &character) {
        Items inventory(data, character);
        for (auto &starter : data.items.at("StarterEquipment"))
            check(inventory.can_wear(starter.at("Name")),
                  "Every source starter item satisfies skill, alternate-skill and rank requirements");
    };
    auto fresh = data.character_defaults;
    check(data.initialize(fresh), "New character receives starting skill profile");
    equipment(fresh);
    check(fresh.at("LearnedSkills").at("SKILL_SWORD") == 1,
          "Original sword skill does not reindex persisted creation skills");
    check(!data.initialize(fresh), "Second starter profile application changes nothing");
    auto progressed = data.character_defaults;
    progressed["Skills"] = Json::array({{{"Id", 0}, {"Level", 19}}, {{"Id", 3}, {"Level", 8}}});
    progressed["LearnedSkills"] = {{"SKILL_MINING", 9}};
    progressed["SkillExperience"] = {{"SKILL_NAVIGATE", 1234}};
    progressed["Money"] = 6543;
    progressed["Items"] = {{"2", {{"Name", "KEEP"}, {"Amount", 7}}}};
    auto keep = progressed.at("Items");
    check(data.initialize(progressed), "Existing character receives missing original starter skills");
    check(data.skill(progressed, "SKILL_NAVIGATE") == 19 && data.skill(progressed, "SKILL_HAND") == 8,
          "Starter repair preserves earned creation skill levels");
    check(progressed.at("SkillExperience").at("SKILL_NAVIGATE") == 1234 &&
              data.skill(progressed, "SKILL_MINING") == 9,
          "Starting profile preserves earned XP and unrelated learned skills");
    check(progressed.at("Money") == 6543 && progressed.at("Items") == keep,
          "Skill repair preserves money and existing inventory verbatim");
    equipment(progressed);
    std::set<int> indexed;
    for (auto &entry : progressed.at("Skills"))
        indexed.insert(entry.at("Id").get<int>());
    check(indexed.size() == progressed.at("Skills").size(),
          "No duplicate indexed starting skills are granted");
    auto original_profile = data.rules["Skills"]["InitialSkills"];
    for (auto &key : original_profile)
        data.rules["Skills"]["InitialSkills"].push_back(key);
    check(!data.initialize(progressed), "Repeated configuration cannot grant duplicate skills");
    auto saved = restart_database({{"Characters", Json::array({progressed})}}).at("Characters")[0];
    check(!data.initialize(saved) && saved == progressed,
          "Real database reconnect keeps initialized profile unchanged");
    equipment(saved);
    check(data.skill(saved, "SKILL_NAVIGATE") == 19 && data.creation.at("Skills") == creation_before,
          "Persistence preserves progress and original creation indices");
    auto legacy = data.character_defaults;
    legacy["Skills"] = Json::array({{{"Id", 0}, {"Level", 5}}});
    legacy["LearnedSkills"] = {{"SKILL_NAVIGATE", 12}, {"SKILL_SWORD", 6}};
    data.initialize(legacy);
    check(data.skill(legacy, "SKILL_NAVIGATE") == 12 &&
              !legacy.at("LearnedSkills").contains("SKILL_NAVIGATE"),
          "Legacy named/indexed duplicate retains highest earned level in one representation");
    check(data.skill(legacy, "SKILL_SWORD") == 6, "Legacy sword progress is never reset to starting level");
    std::cout
        << "PASS original Spanish fallback/native skill cells, starter equipment eligibility, existing "
           "progress/inventory, duplicate configuration, database reload and legacy skill normalization\n";
}
