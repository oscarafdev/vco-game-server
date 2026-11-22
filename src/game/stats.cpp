#include "vco/game/player.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
void Player::compute_stats() {
    auto &c = character();
    auto &body = data.rules["Character"];
    auto &combat = data.rules["Combat"];
    std::string fight = "SKILL_HAND";
    std::unordered_map<std::string, int> worn;
    for (auto &item : c["Bags"]["4"]) {
        auto name = item.value("Name", std::string{});
        if (!data.catalog.contains(name))
            continue;
        auto &p = data.catalog[name];
        switch (p.value("Kind", 0)) {
        case 5:
            fight = "SKILL_SWORD";
            break;
        case 6:
            fight = "SKILL_FALCHION";
            break;
        case 7:
            fight = "SKILL_AXE";
            break;
        case 8:
            fight = "SKILL_SHOT";
            break;
        }
        int maximum = p.value("DFGMax", 0);
        if (maximum > 0 && item.value("WearLoss", 0) >= maximum)
            continue;
        for (auto key : {"AddMaxHP", "AddMaxSP", "AddAT", "AddDF", "AddHitRatio", "AddDodgeRatio"})
            worn[key] += p.value(key, 0);
    }
    auto unique = [&](const std::string &key) {
        for (auto &u : c["UniqueSkills"])
            if (u["Key"] == key)
                return u.value("Level", 1);
        return 0;
    };
    int skill = data.skill(c, fight), bare = data.skill(c, "SKILL_HAND");
    int penalty = combat["DefencePercent"].value(fight, 0);
    int percent = 100 + penalty + combat.value("DefencePromotionPercentPerLevel", 10) * unique("US_HAND2");
    int flat = 0;
    if (state_active("IsUSAxe3")) {
        percent -= std::min(0, penalty);
        flat = combat["DefensiveStanceDefencePerLevel"].get<int>() * std::max(0, unique("US_AXE3") - 1);
    }
    properties["MaxHP"] =
        body.value("BaseHp", 100) + body.value("HpPerBareHandedLevel", 10) * bare + worn["AddMaxHP"];
    int spirit = 0;
    for (auto &key : data.skill_profiles["MaxSpStunts"])
        spirit += unique(key);
    properties["MaxSP"] = body.value("BaseSp", 100) +
                          body.value("SpPerMedicineLevel", 10) * data.skill(c, "SKILL_LEECHCRAFT") +
                          body.value("SpPerSpiritStuntLevel", 5) * spirit + worn["AddMaxSP"];
    int attack = combat.value("BaseAttack", 1) + skill + worn["AddAT"];
    if (state_active("IsUSSword3"))
        attack = attack * (100 + combat["BuffPercentPerLevel"].get<int>() * unique("US_SWORD3")) / 100;
    int hit =
        combat.value("BaseHitRatio", 80) + skill + combat["HitBonus"].value(fight, 0) + worn["AddHitRatio"];
    if (state_active("IsUSFalchion3")) {
        percent -= combat["DebuffPercentPerLevel"].get<int>() * unique("US_FALCHION3");
        hit += combat["BuffPercentPerLevel"].get<int>() * unique("US_FALCHION3");
    }
    properties["AT"] = std::max(1, attack);
    properties["DF"] = std::max(
        0, (worn["AddDF"] + (fight == "SKILL_HAND" ? bare / 2 : 0)) * std::max(0, percent) / 100 + flat);
    properties["HitRatio"] = std::max(0, hit);
    properties["DodgeRatio"] = std::max(0, bare + worn["AddDodgeRatio"]);
    int total = 0;
    for (auto &row : data.skill_rows(c))
        total += row[1].get<int>();
    properties["Level"] = total;
    properties["FightSkill"] = fight;
}
} // namespace vco::game
