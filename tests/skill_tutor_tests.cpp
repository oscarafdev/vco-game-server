#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void skill_tutor_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    {
        Player wrong(data, "tutor-wrong-npc");
        auto record = data.character_defaults;
        record["Name"] = "TutorWrongNpc";
        const auto bank = data.npc(101);
        check(bank != nullptr && data.npc(-1) == nullptr, "Configured NPC lookup rejects unknown IDs");
        record["Scene"] = bank->at("Scene");
        record["Position"] = {bank->at("X"), bank->at("Y"), bank->at("Z")};
        record["Money"] = 10000;
        wrong.document = {{"Characters", Json::array({record})}};
        wrong.begin();
        wrong.talk(101);
        wrong.checkpoint();
        const auto before = wrong.character();
        wrong.output.clear();
        wrong.choose_option(101, 7);
        check(std::find(wrong.output.begin(), wrong.output.end(), protocol::script("ShowSkillTeacher")) ==
                  wrong.output.end(),
              "A forged instructor option cannot open lessons at the bank");
        for (int operation = 1; operation <= 6; ++operation)
            wrong.command({"Skill", std::to_string(operation), "SKILL_SHIPBUILDING"});
        check(wrong.character() == before && wrong.talking == 101,
              "A nearby non-instructor cannot teach, promote, grant titles or consume points/money");
        wrong.checkpoint();
        check(wrong.character() == before, "Rejected lesson also preserves the normal checkpoint state");
        Player reconnect(data, "tutor-wrong-reconnect");
        reconnect.document = restart_database(wrong.document);
        reconnect.begin();
        check(reconnect.character() == before,
              "Rejected lesson preserves every character field through SQLite reconnect");
    }
    Player p(data, "tutor-session");
    auto record = data.character_defaults;
    record["Name"] = "TutorFixture";
    record["Scene"] = 1024001;
    record["Position"] = {8, 23.16f, 18};
    record["Money"] = 10000;
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.talk(100);
    p.choose_option(100, 7);
    auto last = [&](const Bytes &packet) {
        auto found = std::find(p.output.rbegin(), p.output.rend(), packet);
        return found == p.output.rend() ? -1
                                        : int(p.output.size() - 1 - std::distance(p.output.rbegin(), found));
    };
    int close = last(protocol::script("CloseMenu")), show = last(protocol::script("ShowSkillTeacher"));
    check(close >= 0 && show > close && p.talking == 100,
          "Original lesson window opens after hiding dialogue while keeping bound NPC context");
    p.command({"Skill", "1", "SKILL_SHIPBUILDING"});
    check(p.character().at("Money") == 2000 && data.skill(p.character(), "SKILL_SHIPBUILDING") == 1,
          "Bound original lesson costs eight thousand and grants its original skill");
    p.command({"Skill", "1", "SKILL_SHIPBUILDING"});
    check(p.character().at("Money") == 2000, "Repeated lesson cannot charge again");
    p.motion = {60, -50, 60, -50, 4};
    p.command({"Skill", "1", "SKILL_ALCHEMY"});
    check(p.talking == 0 && p.character().at("Money") == 2000,
          "Lesson panel cannot bypass NPC reach after moving away");
    auto shown = std::count(p.output.begin(), p.output.end(), protocol::script("ShowSkillTeacher"));
    p.open_tutor();
    check(std::count(p.output.begin(), p.output.end(), protocol::script("ShowSkillTeacher")) == shown,
          "Unbound tutor window cannot reopen from afar");
    p.checkpoint();
    Player reconnect(data, "tutor-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    check(reconnect.character().at("Money") == 2000 &&
              data.skill(reconnect.character(), "SKILL_SHIPBUILDING") == 1,
          "Original paid lesson and debit survive actual SQLite reconnect");
    std::cout << "PASS original skill tutor: dialogue/window order, bound learning, original fee, replay, "
                 "reach and SQLite reconnect\n";
}
