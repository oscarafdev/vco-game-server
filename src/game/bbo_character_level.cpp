#include "vco/game/bbo_character_level.hpp"
#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/player.hpp"
#include "vco/game/skill_progress.hpp"
#include <limits>

namespace vco::game {
namespace {
constexpr std::int64_t experience_radix = std::numeric_limits<std::int32_t>::max();

bool is_bbo(const Player &player) {
    return protocol::client_variant(player.data.config) == protocol::ClientVariant::BountyBay;
}

int work_level(Player &player) {
    auto &character = player.character();
    const auto skill_total = std::max(1, player.properties.at("Level").get<int>());
    if (bbo_profession(character) == 0)
        return skill_total;
    const auto stored = character.find("WorkLevel");
    if (stored != character.end() && stored->is_number_integer() && *stored >= skill_total &&
        *stored <= std::numeric_limits<int>::max())
        return stored->get<int>();
    character["WorkLevel"] = skill_total;
    player.dirty = true;
    return skill_total;
}

Json level_experience(const Player &player) {
    const auto &character = player.character();
    const auto &rules = player.data.rules.at("Skills");
    std::int64_t experience = 0, needed = 0;
    for (const auto &row : player.data.skill_rows(character)) {
        const auto &key = row.at(0).get_ref<const std::string &>();
        const int level = row.at(1);
        if (level <= 0 || level >= skill_level_cap(rules, skill_promoted(character, key)))
            continue;
        experience += std::max<std::int64_t>(0, row.at(2).get<std::int64_t>());
        needed += row.at(3).get<std::int64_t>();
    }
    needed = std::max<std::int64_t>(1, needed);
    return {{"WorkExp", experience % experience_radix},
            {"WorkExpMax", needed % experience_radix},
            {"MultWorkExp", experience / experience_radix},
            {"MultWorkExpMax", needed / experience_radix}};
}
} // namespace

void project_bbo_character_level(Player &player, BboLevelProjection mode) {
    if (!is_bbo(player))
        return;
    const auto level = work_level(player);
    auto experience = level_experience(player);
    auto &properties = player.properties;
    if (mode == BboLevelProjection::initial) {
        properties["WorkLevel"] = level;
        properties.update(experience);
        return;
    }
    const bool changed_level = properties.value("WorkLevel", 0) != level;
    if (changed_level)
        player.set("WorkLevel", level);
    bool needs_experience = mode == BboLevelProjection::scene_ready;
    for (auto entry = experience.begin(); entry != experience.end(); ++entry)
        needs_experience |= !properties.contains(entry.key()) || properties.at(entry.key()) != *entry;
    if (!needs_experience)
        return;
    properties.update(experience);
    if (mode == BboLevelProjection::scene_ready && !changed_level)
        experience["WorkLevel"] = level;
    // BBO reads the four XP fields together for the original HUD.
    player.send(player.data.packets.properties(1, experience));
}

void notify_bbo_level_up(Player &player) {
    if (is_bbo(player))
        player.send(
            protocol::script("scUpLevel " + std::to_string(player.properties.at("Level").get<int>())));
}
} // namespace vco::game
