#include "vco/game/player.hpp"
namespace vco::game {
int Player::unique(const std::string &key) const {
    for (auto &entry : character()["UniqueSkills"])
        if (entry["Key"] == key)
            return entry.value("Level", 1);
    return 0;
}
void Player::skill_level(const std::string &key, int level) {
    auto &c = character();
    auto found = std::find(data.creation["Skills"].begin(), data.creation["Skills"].end(), key);
    if (found == data.creation["Skills"].end()) {
        c["LearnedSkills"][key] = level;
        return;
    }
    int index = found - data.creation["Skills"].begin();
    for (auto &entry : c["Skills"])
        if (entry["Id"] == index) {
            entry["Level"] = level;
            return;
        }
    c["Skills"].push_back({{"Id", index}, {"Level", level}});
}
void Player::skill_state() {
    auto &c = character();
    send(data.packets.table_clear("Skill"));
    send(data.packets.table_rows("Skill", data.skill_rows(c)));
    Json advanced = Json::array(), unique = Json::array();
    for (auto &key : c["AdvancedSkills"])
        advanced.push_back({key, 1});
    for (auto &entry : c["UniqueSkills"]) {
        std::string skill;
        for (auto &definition : data.unique_skills)
            if (definition["Key"] == entry["Key"]) {
                skill = definition["Skill"];
                break;
            }
        unique.push_back({entry["Key"], entry["Level"], 0, skill});
    }
    for (auto [name, rows] :
         std::array<std::pair<std::string, Json>, 2>{{{"SkillAdv", advanced}, {"UniqueSkill", unique}}}) {
        send(data.packets.table_clear(name));
        if (!rows.empty())
            send(data.packets.table_rows(name, rows));
    }
}
void Player::gain_skill(const std::string &key, std::int64_t amount) {
    auto &c = character();
    int level = data.skill(c, key);
    if (amount <= 0 || level <= 0)
        return;
    auto &rules = data.rules["Skills"];
    bool advanced =
        std::find(c["AdvancedSkills"].begin(), c["AdvancedSkills"].end(), key) != c["AdvancedSkills"].end();
    int cap = rules.value(advanced ? "PhaseTwoCap" : "PhaseOneCap", advanced ? 100 : 31);
    if (level >= cap)
        return;
    auto experience = std::int64_t(c["SkillExperience"].value(key, 0)) + amount;
    bool raised = false;
    auto next = [&](int value) { return data.experience_next(value); };
    while (level < cap && experience >= next(level)) {
        experience -= next(level);
        ++level;
        raised = true;
    }
    if (level >= cap)
        experience = 0;
    c["SkillExperience"][key] = std::min<std::int64_t>(2147483647, experience);
    dirty = true;
    if (raised) {
        skill_level(key, level);
        int total_limit = rules.value("TotalLevelCap", 1700);
        while (total_limit > 0) {
            auto rows = data.skill_rows(c);
            int total = 0, lowest = 2147483647;
            std::string reduce;
            for (auto &row : rows) {
                int current = row[1];
                total += current;
                if (row[0] != key && current > 1 && current < lowest) {
                    reduce = row[0];
                    lowest = current;
                }
            }
            if (total <= total_limit || reduce.empty())
                break;
            skill_level(reduce, lowest - 1);
            c["SkillExperience"].erase(reduce);
            send(protocol::system_message(data.text("skill.totalCapDrop",
                                                    "The total of your skill levels is at its limit, so your "
                                                    "lowest skill dropped one level."),
                                          1));
        }
        send(protocol::system_message(
            data.text(level >= cap && !advanced ? "skill.phaseComplete" : "skill.levelUp",
                      level >= cap && !advanced
                          ? "Your skill reached level {0}. Visit a Skill Tutor to open its second phase."
                          : "Your skill reached level {0}.",
                      {std::to_string(level)}),
            3));
        skill_state();
        refresh_stats();
        dirty = true;
    } else {
        auto rows = data.skill_rows(c);
        for (std::size_t index = 0; index < rows.size(); ++index)
            if (rows[index][0] == key) {
                send(data.packets.table_cell("Skill", index, 2, c["SkillExperience"][key]));
                break;
            }
    }
}
} // namespace vco::game
