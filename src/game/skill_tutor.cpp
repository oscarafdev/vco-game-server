#include "vco/game/items.hpp"
#include "vco/game/bbo_character_level.hpp"
#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
namespace {
bool has(const Json &list, const std::string &value) {
    return std::find(list.begin(), list.end(), value) != list.end();
}
} // namespace
void Player::open_tutor() {
    if (!require_npc_service("SkillTutor"))
        return;
    send(protocol::script("CloseMenu"));
    tutor_lists();
    send(protocol::script("ShowSkillTeacher"));
}
void Player::tutor_lists() {
    auto &c = character();
    auto &rules = data.rules["Skills"];
    std::string learn = "laSkill", promote = "laAdvSkill", unique_list = "laUSkill", titles = "laTitle";
    for (auto &lesson : data.lessons) {
        std::string key = lesson["Key"];
        if (data.skill(c, key) <= 0)
            learn += " " + key + " " + std::to_string(lesson["Price"].get<int>());
    }
    int cost = c["AdvancedSkills"].size() >= rules["FreePromotions"].get<std::size_t>()
                   ? rules["PaidPromotionFee"].get<int>()
                   : rules["PromotionFee"].get<int>();
    for (auto &row : data.skill_rows(c)) {
        std::string key = row[0];
        if (!has(c["AdvancedSkills"], key))
            promote += " " + key + " " + std::to_string(cost);
    }
    std::vector<Json> definitions;
    for (auto &definition : data.unique_skills)
        if (data.skill(c, definition["Skill"]) > 0)
            definitions.push_back(definition);
    auto order = [&](const Json &d) {
        std::string key = d["Key"];
        if (unique(key) > 0)
            return 0;
        if (d["Active"].get<bool>())
            return 1;
        for (auto profile : {"LoadStunts", "MaxSpStunts", "OtherWorkingStunts"})
            if (has(data.skill_profiles[profile], key))
                return 2;
        return 3;
    };
    std::stable_sort(definitions.begin(), definitions.end(),
                     [&](auto &a, auto &b) { return order(a) < order(b); });
    std::size_t length = 0;
    for (auto &d : definitions) {
        std::string key = d["Key"], skill = d["Skill"];
        std::string entry = " " + skill + " " + key + " " + std::to_string(unique(key)) + " " +
                            std::to_string(rules["StuntPrice"].get<int>() * (unique(key) + 1));
        if (length + entry.size() > 1000)
            break;
        length += entry.size();
        unique_list += entry;
    }
    for (auto it = data.skill_titles.begin(); it != data.skill_titles.end(); ++it)
        titles += " " + it.key() + " " + it.value().get<std::string>() + " " +
                  std::to_string(rules["TitlePrice"].get<int>());
    for (auto &message : {learn, promote, unique_list, titles})
        send(protocol::script(message));
}
void Player::tutor(int kind, const std::string &name) {
    const auto instructor = require_npc_service("SkillTutor");
    if (!instructor)
        return;
    auto &c = character();
    auto &rules = data.rules["Skills"];
    auto pay = [&](int cost) {
        if (c.value("Money", 0) < cost) {
            send(protocol::system_message(
                data.text("skill.noMoney", "Not enough coins to learn the skill/promote!")));
            return false;
        }
        c["Money"] = c.value("Money", 0) - cost;
        set("Money", c["Money"]);
        return true;
    };
    auto points = [&](int cost) {
        if (c.value("GamePoints", 0) < cost) {
            send(protocol::system_message("That costs " + std::to_string(cost) + " points and you have " +
                                          std::to_string(c.value("GamePoints", 0)) + "."));
            return false;
        }
        c["GamePoints"] = c.value("GamePoints", 0) - cost;
        return true;
    };
    if (kind == 1) {
        const Json *selected = nullptr;
        for (auto &lesson : data.lessons)
            if (lesson["Key"] == name) {
                selected = &lesson;
                break;
            }
        if (!selected || data.skill(c, name) > 0) {
            send(protocol::system_message(
                data.text("skill.cannotLearn", "You cannot learn that skill here.")));
            return;
        }
        auto &lesson = *selected;
        if (lesson["AnyBattleSkill"].get<bool>()) {
            bool permitted = false;
            for (auto &battle : data.skill_profiles["BattleSkills"])
                if (data.skill(c, battle) >= lesson["RequiredLevel"].get<int>())
                    permitted = true;
            if (!permitted)
                return;
        }
        std::string required = lesson["Requires"];
        if (!required.empty() && data.skill(c, required) < lesson["RequiredLevel"].get<int>())
            return;
        if (!pay(lesson["Price"]))
            return;
        skill_level(name, 1);
        if (rules["GrantedStunts"].contains(name) && unique(rules["GrantedStunts"][name]) == 0)
            c["UniqueSkills"].push_back({{"Key", rules["GrantedStunts"][name]}, {"Level", 1}});
        if (rules["GrantedTools"].contains(name)) {
            auto before = c;
            Items items(data, c);
            if (items.give(product(rules["GrantedTools"][name], 1), 3))
                sync_inventory(before);
        }
    } else if (kind == 2) {
        if (data.skill(c, name) < rules["PhaseOneCap"].get<int>() || has(c["AdvancedSkills"], name) ||
            c["AdvancedSkills"].size() >= rules["PromotedSkillLimit"].get<std::size_t>())
            return;
        int cost = c["AdvancedSkills"].size() >= rules["FreePromotions"].get<std::size_t>()
                       ? rules["PaidPromotionFee"].get<int>()
                       : rules["PromotionFee"].get<int>();
        if (!pay(cost))
            return;
        c["AdvancedSkills"].push_back(name);
        std::sort(c["AdvancedSkills"].begin(), c["AdvancedSkills"].end());
    } else if (kind == 3) {
        const Json *definition = nullptr;
        for (auto &entry : data.unique_skills)
            if (entry["Key"] == name) {
                definition = &entry;
                break;
            }
        if (!definition || data.skill(c, (*definition)["Skill"]) <= 0)
            return;
        int next = unique(name) + 1, tutor_cap = instructor->at("StuntCap");
        bool ultimate = has(data.skill_profiles["UltimateStunts"], name),
             late = has(data.skill_profiles["LateStunts"], name);
        int maximum = rules[ultimate ? "UltimateStuntLevelMax" : "StuntLevelMax"],
            needed =
                std::max(1, rules["StuntLevelStep"].get<int>() * next - rules["StuntLevelOffset"].get<int>());
        if (ultimate)
            needed = std::max(needed, rules["UltimateStuntSkillLevel"].get<int>());
        if (late)
            needed = std::max(needed, rules["LateStuntSkillLevel"].get<int>());
        if (next > maximum || next > tutor_cap || data.skill(c, (*definition)["Skill"]) < needed)
            return;
        int available = 0;
        for (auto &row : data.skill_rows(c))
            if (row[0] == (*definition)["Skill"])
                available = row[4];
        if (available < 1 || !pay(rules["StuntPrice"].get<int>() * next))
            return;
        bool found = false;
        for (auto &entry : c["UniqueSkills"])
            if (entry["Key"] == name) {
                entry["Level"] = next;
                found = true;
                break;
            }
        if (!found)
            c["UniqueSkills"].push_back({{"Key", name}, {"Level", 1}});
    } else if (kind == 4) {
        if (!data.skill_titles.contains(name) || data.skill(c, name) <= 0)
            return;
        std::string title = data.skill_titles[name];
        if (has(c["Titles"], title) || !pay(rules["TitlePrice"]))
            return;
        grant_title(title);
    } else if (kind == 5) {
        if (!has(c["AdvancedSkills"], name) || !points(rules["DemotePoints"]))
            return;
        auto &advanced = c["AdvancedSkills"];
        advanced.erase(std::remove(advanced.begin(), advanced.end(), Json(name)), advanced.end());
        skill_level(name, std::min(data.skill(c, name), rules["PhaseOneCap"].get<int>()));
        c["SkillExperience"].erase(name);
        auto &unique = c["UniqueSkills"];
        unique.erase(std::remove_if(unique.begin(), unique.end(),
                                    [&](auto &u) {
                                        for (auto &d : data.unique_skills)
                                            if (d["Key"] == u["Key"] && d["Skill"] == name)
                                                return true;
                                        return false;
                                    }),
                     unique.end());
    } else if (kind == 6) {
        if (unique(name) <= 0 || !points(rules["ForgetStuntPoints"]))
            return;
        auto &entries = c["UniqueSkills"];
        entries.erase(
            std::remove_if(entries.begin(), entries.end(), [&](auto &entry) { return entry["Key"] == name; }),
            entries.end());
    } else
        return;
    dirty = true;
    if (kind == 1)
        refresh_bbo_profession_objectives(*this, true);
    skill_state();
    tutor_lists();
    refresh_stats();
    if (kind == 1)
        notify_bbo_level_up(*this);
}
} // namespace vco::game
