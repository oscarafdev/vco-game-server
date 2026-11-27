#include "file_fixture.hpp"
#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "table_client_fixture.hpp"
#include "vco/game/bbo_character_level.hpp"
#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/bbo_quest_catalogue.hpp"
#include <limits>

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
const std::string source =
    "[NewTask-1-740]\nname=Hero\n[NewTask-1-740]\nname=Hero\n"
    "[NewTask-1-740-T]\nname=Original\x85 text; https://example.invalid/\n"
    "[NewTask-1-740-N]\nname=Choose profession. \\LAskGoToObj CJ024001 NPC02474#Mentor\\E\\#\n"
    "[NewTask-1-740-B]\nname=50 EXP \\LShowItem ZZB005085.ini#Cutlass\\E\\#\n"
    "[NewTask-100-1001]\nname=Story Hero\n[NewTask-1-741]\nname=Skill Master\n"
    "[NewTask-100-1002]\nname=Story Skill Master\n"
    "[NewTask-100-740]\nname=Different group\n"
    "[NewTask-1-2147483648]\nname=Invalid identifier\n";
vco::Json record(vco::game::Data &data) {
    auto character = data.character_defaults;
    character["Name"] = "ProfessionFixture";
    character["Money"] = 10000;
    character["Prologue"] = {{"Step", "Completed"}};
    character["Quests"] = vco::Json::array();
    for (const auto &contract : data.bbo_profession_quests)
        character["Quests"].push_back({{"Id", contract.at("Id")},
                                       {"Group", contract.at("Group")},
                                       {"Count", 0},
                                       {"Date", "2026-11-23"}});
    return character;
}

void check_character_levels(vco::game::Data &data) {
    using namespace vco;
    using namespace vco::game;
    Player player(data, "bbo-level-fixture");
    auto initial = record(data);
    initial["WorkType"] = 1;
    player.document = {{"Characters", Json::array({initial})}};
    player.begin();
    constexpr auto skill = "SKILL_HAND";
    const int level = player.properties.at("Level");
    const auto needed = player.properties.at("WorkExpMax").get<int>();
    const auto first_threshold = data.experience_next(data.skill(player.character(), skill));
    check(level >= 1 && player.properties.at("WorkLevel") == level && player.character().at("WorkLevel") == level &&
              player.properties.at("WorkExp") == 0 && needed >= first_threshold,
          "An existing BBO character derives its visible and saved level from learned skills");

    player.output.clear();
    player.gain_skill(skill, first_threshold - 1);
    const auto progress = data.packets.properties(
        1, {{"WorkExp", first_threshold - 1}, {"WorkExpMax", needed}, {"MultWorkExp", 0}, {"MultWorkExpMax", 0}});
    check(player.properties.at("Level") == level &&
              std::find(player.output.begin(), player.output.end(), progress) != player.output.end(),
          "Partial progress sends all linked XP fields before any level changes");

    player.output.clear();
    player.gain_skill(skill, 2);
    const auto notification = protocol::script("scUpLevel " + std::to_string(level + 1));
    check(player.properties.at("Level") == level + 1 && player.properties.at("WorkLevel") == level + 1 &&
              player.properties.at("WorkExp") == 1 && player.character().at("WorkLevel") == level + 1 &&
              std::count(player.output.begin(), player.output.end(), notification) == 1,
          "Crossing a skill threshold raises the character level and keeps surplus XP");

    player.checkpoint();
    Player restored(data, "bbo-level-reconnect");
    restored.document = restart_database(player.document);
    restored.begin();
    check(restored.character() == player.character() && restored.properties.at("WorkLevel") == level + 1 &&
              restored.properties.at("WorkExp") == 1 &&
              restored.properties.at("WorkExpMax") == player.properties.at("WorkExpMax"),
          "SQLite reconnect reconstructs the complete BBO level and XP state");
    restored.output.clear();
    restored.handle(protocol::Writer(15).data);
    check(std::find(restored.output.begin(), restored.output.end(),
                    data.packets.properties(1, {{"WorkExp", 1},
                                                {"WorkExpMax", restored.properties.at("WorkExpMax")},
                                                {"MultWorkExp", 0},
                                                {"MultWorkExpMax", 0},
                                                {"WorkLevel", level + 1}})) != restored.output.end(),
          "The original scene-loaded message refreshes the HUD level and XP");

    auto &factor = data.rules["Skills"]["ExperienceFactor"];
    const auto previous_factor = factor;
    factor = std::numeric_limits<std::int32_t>::max();
    restored.character()["WorkLevel"] = level + 10;
    project_bbo_character_level(restored, BboLevelProjection::initial);
    factor = previous_factor;
    check(restored.properties.at("Level") == level + 1 && restored.properties.at("WorkLevel") == level + 10 &&
              restored.properties.at("MultWorkExpMax").get<int>() > 0 &&
              restored.properties.at("WorkExpMax") == 0,
          "Stored career levels remain valid and large XP requirements use the native two-field representation");
}
} // namespace

void bbo_profession_quests_tests() {
    using namespace vco;
    using namespace vco::game;
    TemporaryFile file(".idres");
    file.write(Bytes(source.begin(), source.end()));
    auto catalogue = BboQuestCatalogue::load(file.path);
    check(catalogue.quests().size() == 5 && catalogue.find({1, 740})->title == "Hero" &&
              catalogue.find({100, 740})->title == "Different group",
          "Original mission identities preserve group boundaries and identical duplicate headers");
    const auto hero = catalogue.find({1, 740});
    check(protocol::latin1(hero->description) == "Original\x85 text; https://example.invalid/" &&
              hero->objective_links.size() == 1 &&
              hero->objective_links[0].arguments == std::vector<std::string>{"CJ024001", "NPC02474"} &&
              hero->reward_links[0].arguments == std::vector<std::string>{"ZZB005085.ini"},
          "Original ANSI bytes, inline punctuation and native NPC/item links survive without substitutions");
    const auto conflicting = source + "[NewTask-1-740]\nname=Conflicting title\n";
    file.write(Bytes(conflicting.begin(), conflicting.end()));
    bool rejected = false;
    try {
        (void)BboQuestCatalogue::load(file.path);
    } catch (const std::runtime_error &) {
        rejected = true;
    }
    check(rejected, "Conflicting mission definitions cannot silently replace original text");
    auto config = game_fixture_settings();
    config["ClientProtocol"] = "bbo";
    if (const auto root = std::getenv("VCO_BBO_RESOURCE_PATH"))
        config["ResourcePath"] = root;
    Data data(config);
    if (std::getenv("VCO_BBO_RESOURCE_PATH")) {
        int profession = 0, story = 0;
        for (const auto &[key, quest] : data.bbo_quests->quests()) {
            check(!quest.title.empty(), "Original BBO profession/story entries retain their title");
            key.group == 1 ? ++profession : ++story;
        }
        check(profession == 27 && story == 207,
              "Original ENG catalogue contains 27 profession and 207 story missions");
        const auto old_hero = data.bbo_quests->find({1, 740});
        const auto story_hero = data.bbo_quests->find({100, 1001});
        check(old_hero && story_hero && old_hero->reward_links.size() == 3 &&
                  story_hero->reward_links.size() == 4 &&
                  story_hero->reward_links[0].arguments[0] == "ZZB005099.ini" &&
                  old_hero->reward.find("Exp 50 Money 8000") != std::string::npos &&
                  story_hero->reward.find("EXP 200 Money 8000") != std::string::npos,
              "Different original hero rewards retain exact weapon variants and experience, with no guessed "
              "fallback");
    } else
        data.bbo_quests = std::make_shared<const BboQuestCatalogue>(catalogue);
    check(data.packets.has("WorkType"), "Only the BBO profile declares the native profession property");
    check_character_levels(data);
    for (int profession = 1; profession <= 5; ++profession) {
        Player player(data, "profession-fixture");
        player.document = {{"Characters", Json::array({record(data)})}};
        player.begin();
        TableClientFixture client(data.packets.tables());
        client.consume(player);
        check(client.rows("Task_Accepted")[0][1] == 1250000001u &&
                  client.rows("Task_Accepted")[2][1] == 1250000100u,
              "Native journal state encodes the original profession/story groups instead of the legacy "
              "fallback");
        auto expected = player.character();
        expected["WorkType"] = profession;
        expected["WorkLevel"] = std::max(1, player.properties.at("Level").get<int>());
        expected["Quests"][0]["Count"] = 1;
        expected["Quests"][2]["Count"] = 1;
        player.handle(
            protocol::Writer(0x10).zeros(28).cstring("SelectWork " + std::to_string(profession)).data);
        check(player.character() == expected && player.properties.at("WorkType") == profession,
              "Native profession choice persists its identifier, derived level and matching objectives");
        const auto profession_packet = protocol::Writer(13).u32(1).u16(1).u16(212).u32(profession).data;
        check(
            std::find(player.output.begin(), player.output.end(), profession_packet) != player.output.end(),
            "Native WorkType reply uses the appended U32 property index and original property-packet layout");
        player.dirty = false;
        for (const auto &text : {"SelectWork " + std::to_string(profession), std::string("SelectWork 0"),
                                 std::string("SelectWork 6"), std::string("SelectWork 1junk"),
                                 std::string("SelectWork 99999999999"), std::string("NewTaskOk 0 1001"),
                                 std::string("NewTaskOk 0 741"), std::string("NewTaskOk 1 1001"),
                                 "SelectWork " + std::to_string(profession == 1 ? 2 : 1)})
            player.handle(protocol::Writer(0x0b).cstring(text).data);
        check(player.character() == expected && !player.dirty,
              "Replays, invalid inputs, unverified career changes and incomplete mission contracts never "
              "grant rewards");
        Player restored(data, "profession-reconnected");
        restored.document = restart_database(player.document);
        restored.begin();
        check(restored.character() == expected && restored.properties.at("WorkType") == profession,
              "Profession choice and original objective progress survive SQLite close/reopen");
    }
    Player invalid_profession(data, "profession-invalid-saved");
    auto invalid_record = record(data);
    invalid_record["WorkType"] = "unknown";
    invalid_profession.document = {{"Characters", Json::array({invalid_record})}};
    invalid_profession.begin();
    const auto invalid_saved = invalid_profession.character();
    invalid_profession.command({"SelectWork", "1"});
    check(invalid_profession.character() == invalid_saved,
          "An unknown saved profession cannot be overwritten by treating it as a fresh character");
    const auto original_catalogue = data.bbo_quests;
    data.bbo_quests = std::make_shared<const BboQuestCatalogue>();
    Player missing_catalogue(data, "profession-missing-original-data");
    auto missing_record = record(data);
    missing_record["WorkType"] = 1;
    missing_catalogue.document = {{"Characters", Json::array({missing_record})}};
    missing_catalogue.begin();
    check(missing_catalogue.character()["Quests"][0]["Count"] == 0,
          "Missing original mission text cannot silently activate a curated objective evaluator");
    data.bbo_quests = original_catalogue;
    Player learner(data, "profession-learner");
    learner.document = {{"Characters", Json::array({record(data)})}};
    learner.begin();
    learner.travel(1024001, Vec3{8, 23.16f, 16});
    learner.talking = 100;
    learner.character()["Money"] = 0;
    learner.tutor(1, "SKILL_MINING");
    check(learner.character()["Quests"][1]["Count"] == 0 && learner.character()["Quests"][3]["Count"] == 0,
          "Failed tutor purchases and initial skills cannot falsely satisfy the learn-skill mission");
    learner.character()["Money"] = 10000;
    learner.tutor(1, "SKILL_MINING");
    check(data.skill(learner.character(), "SKILL_MINING") == 1 &&
              learner.character()["Quests"][1]["Count"] == 1 &&
              learner.character()["Quests"][3]["Count"] == 1,
          "A successful original tutor action updates both supported learn-skill objectives");
    const auto learned = learner.character();
    learner.command({"NewTaskOk", "0", "741"});
    learner.talk_quests(100);
    check(learner.character() == learned && learner.character()["CompletedQuests"].empty(),
          "Completed objectives cannot bypass missing original giver/eligibility/reward contracts");
    learner.character()["Quests"].push_back({{"Id", 44}, {"Group", 100}, {"Count", 999}});
    const auto alliance = data.npc(110);
    learner.travel(alliance->at("Scene"), Vec3{alliance->at("X"), alliance->at("Y"), alliance->at("Z")});
    learner.talking = 110;
    const auto native_collision = learner.character();
    learner.talk_quests(110);
    check(learner.character() == native_collision,
          "Tagged native mission IDs cannot execute a colliding beta reward");
    learner.character()["Quests"].back()["Group"] = "invalid";
    const auto invalid_group = learner.character();
    learner.talk_quests(110);
    check(learner.character() == invalid_group &&
              !bbo_accepted_quest_state(data, learner.character()["Quests"].back()),
          "Malformed native group metadata cannot fall back to a beta reward or journal group");
    auto beta_config = game_fixture_settings();
    Data beta(beta_config);
    check(!beta.packets.has("WorkType") && !beta.packets.has("WorkLevel") && !beta.packets.has("WorkExp") &&
              !beta.bbo_quests && beta.bbo_profession_quests.empty(),
          "Original beta property definitions and mission contracts remain isolated");
    std::cout << "PASS original BBO mission catalogue, native profession selection, tutor objectives, reward "
                 "guards and SQLite reconnect\n";
}
