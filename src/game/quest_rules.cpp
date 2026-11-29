#include "vco/game/quest_rules.hpp"
#include "vco/game/data.hpp"
#include <algorithm>
#include <map>
namespace vco::game {
int quest_return_to(const Json &quest) {
    return quest.at(quest.at("Kind") == "Kill" ? "Giver" : "Target");
}
int quest_record_type(const Json &quest) {
    return quest.at("Kind") == "Kill" ? 1 : 2;
}
bool quest_unlocked(const Json &quest, const std::set<int> &completed) {
    if (!quest.at("PrerequisiteAny").empty()) {
        for (auto &id : quest.at("PrerequisiteAny"))
            if (completed.contains(id.get<int>()))
                return true;
        return false;
    }
    int required = quest.at("Prerequisite");
    return required == 0 || completed.contains(required);
}
void validate_quests(const Data &data) {
    std::map<int, std::vector<int>> requirements;
    std::set<int> npcs;
    for (auto &npc : data.npcs)
        npcs.insert(npc.at("Id").get<int>());
    for (auto &quest : data.quests) {
        int id = quest.at("Id");
        if (id <= 0 || !requirements.emplace(id, std::vector<int>{}).second)
            throw std::runtime_error("Quest IDs must be positive and unique");
    }
    for (auto &quest : data.quests) {
        int id = quest.at("Id");
        auto kind = quest.at("Kind").get<std::string>();
        if ((kind != "Talk" && kind != "Kill" && kind != "Bring") || quest.at("Count").get<int>() <= 0 ||
            quest.at("Gold").get<int>() < 0 || quest.at("Experience").get<int>() < 0 ||
            !npcs.contains(quest.at("Giver").get<int>()) || !npcs.contains(quest_return_to(quest)) ||
            (kind == "Bring" && !data.items.at("Goods").contains(quest.at("Item").get<std::string>())) ||
            quest.at("Prerequisite").get<int>() < 0)
            throw std::runtime_error("Invalid quest: " + std::to_string(id));
        if (auto guild = quest.value("Profession", std::string{}); !guild.empty()) {
            auto &guilds = data.rules.at("Professions");
            if (std::none_of(guilds.begin(), guilds.end(), [&](const Json &g) { return g.at("Key") == guild; }))
                throw std::runtime_error("Unknown quest profession: " + std::to_string(id));
        }
        auto &required = requirements.at(id);
        if (!quest.at("PrerequisiteAny").empty())
            required = quest.at("PrerequisiteAny").get<std::vector<int>>();
        else if (quest.at("Prerequisite").get<int>() > 0)
            required.push_back(quest.at("Prerequisite"));
        for (int predecessor : required)
            if (predecessor == id || !requirements.contains(predecessor))
                throw std::runtime_error("Invalid quest prerequisite: " + std::to_string(id));
        for (auto &reward : quest.at("RewardItems"))
            if (reward.at("Count").get<int>() <= 0 ||
                !data.items.at("Goods").contains(reward.at("Key").get<std::string>()))
                throw std::runtime_error("Invalid quest reward: " + std::to_string(id));
    }
    // Iterative DFS preserves the source cycle rule without depending on call-stack depth.
    std::map<int, int> colour;
    for (auto &[id, required] : requirements) {
        (void)required;
        if (colour[id] == 2)
            continue;
        std::vector<std::pair<int, std::size_t>> stack{{id, 0}};
        colour[id] = 1;
        while (!stack.empty()) {
            auto &[current, index] = stack.back();
            auto &edges = requirements.at(current);
            if (index == edges.size()) {
                colour[current] = 2;
                stack.pop_back();
                continue;
            }
            int next = edges[index++];
            if (colour[next] == 1)
                throw std::runtime_error("Cyclic quest prerequisite: " + std::to_string(next));
            if (colour[next] == 0) {
                colour[next] = 1;
                stack.emplace_back(next, 0);
            }
        }
    }
}
} // namespace vco::game
