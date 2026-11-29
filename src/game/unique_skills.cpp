#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
namespace vco::game {
void Player::use_unique_skill(int row, int item_view, int item_index) {
    auto message = [&](const std::string &text) { send(protocol::system_message(text)); };
    auto &learned = character()["UniqueSkills"];
    if (row < 0 || row >= int(learned.size())) {
        message(data.text("skill.notLearned", "You have not learned that special skill."));
        return;
    }
    auto &entry = learned[row];
    std::string key = entry["Key"];
    const Json *definition = nullptr;
    for (auto &candidate : data.unique_skills)
        if (candidate["Key"] == key)
            definition = &candidate;
    if (!definition)
        return;
    auto &d = *definition;
    if (!d["Active"].get<bool>()) {
        message(data.text("skill.passive", "That special skill is passive: it works without being used."));
        return;
    }
    int allowed = d["Scenes"], flag = !sea ? 1 : data.scene(scene).ocean ? 4 : 2;
    if (!(allowed & flag)) {
        message((allowed & 1)   ? "That special skill can only be used on land."
                : (allowed & 4) ? "That special skill can only be used at sea."
                : (allowed & 2)
                    ? "That special skill can only be used offshore, not on land or on the high sea."
                    : "That special skill can only be used in a boarding battle.");
        return;
    }
    std::string fight = d["FightSkill"];
    if (!fight.empty() && properties.value("FightSkill", std::string{}) != fight) {
        message(
            data.text("skill.weaponRequired", "You are not holding the weapon that special skill needs."));
        return;
    }
    int equipment = d["Equipment"];
    // The reference server fits cannon slots only; ram/hook fitting is not implemented there.
    bool fitted = equipment == 0 || (equipment == 4 && character().value("CannonsLeft", 0) > 0) ||
                  (equipment == 5 && character().value("CannonsRight", 0) > 0);
    if (!fitted) {
        message(equipment == 2 ? "Your ship has no ram fitted." : "Your ship has no grappling hook fitted.");
        return;
    }
    auto now = Clock::now();
    if (skill_ready.contains(key) && skill_ready[key] > now) {
        auto seconds = std::chrono::duration_cast<std::chrono::seconds>(skill_ready[key] - now +
                                                                        std::chrono::milliseconds(999))
                           .count();
        message("That special skill is ready again in " + std::to_string(seconds) + " seconds.");
        return;
    }
    int cost = d["SpCost"];
    if (properties.value("SP", 0) < cost) {
        message("That special skill needs " + std::to_string(cost) + " SP.");
        return;
    }
    if (!perform_stunt(d, entry.value("Level", 1), item_view, item_index))
        return;
    set("SP", properties.value("SP", 0) - cost);
    set("RatioSP", 100 * properties.value("SP", 0) / std::max(1, properties.value("MaxSP", 100)));
    int cooldown = d["CooldownSeconds"];
    skill_ready[key] = now + std::chrono::seconds(cooldown);
    send(protocol::script("UniqueSkillReload " + key + " " + std::to_string(cooldown * 1000)));
    dirty = true;
}
bool Player::perform_stunt(const Json &d, int level, int item_view, int item_index) {
    std::string key = d["Key"];
    auto &rules = data.rules["Combat"];
    if (key == "US_SWORD1")
        return strike_stunt(level, "OnUSSword1", "Hit");
    if (key == "US_FALCHION1")
        return strike_stunt(level, "OnUSFalchion1", "DF");
    if (key == "US_AXE1")
        return strike_stunt(level, "OnUSAxe1", "Dodge");
    if (key == "US_SHOT1")
        return strike_stunt(level, "OnUSShot1", "");
    if (key == "US_SHOT3")
        return strike_stunt(level, "", "", 1, 100 + rules["SnipingBonusPercentPerLevel"].get<int>() * level);
    if (key == "US_SWORD4")
        return strike_stunt(level, "", "", rules["SwordDanceHits"]);
    if (key == "US_AXE4")
        return strike_stunt(level, "", "", 1, rules["RageOfGodPercent"], true);
    for (auto [skill, state] :
         std::array<std::pair<const char *, const char *>, 5>{{{"US_SWORD3", "IsUSSword3"},
                                                               {"US_FALCHION3", "IsUSFalchion3"},
                                                               {"US_FALCHION4", "IsUSFalchion4"},
                                                               {"US_AXE3", "IsUSAxe3"},
                                                               {"US_SHOT4", "IsUSShot4"}}})
        if (key == skill) {
            start_state(state, rules[key == "US_SHOT4" ? "HolyGunSeconds" : "StuntSeconds"]);
            return true;
        }
    if (key == "US_ATTACK") {
        sea_strategy(1, 30 + 5 * level);
        return true;
    }
    if (key == "US_CHASE") {
        auto target = data.sea_world->find(sea_target, scene);
        if (!target || target->dead) {
            send(protocol::system_message(
                data.text("naval.pursuitNeedsTarget", "Pursuit needs a target: attack a ship first.")));
            return false;
        }
        sea_strategy(2, 10 + 2 * level);
        return true;
    }
    if (key == "US_SPEEDUP") {
        int limit = data.sea_data["Rules"]["FullSpeedSailPercent"];
        if (limit > 0 && 100 * character()["ShipSail"].get<int>() >= ship_max("Sail") * limit) {
            send(protocol::system_message(
                "Full Speed can only be applied when Sail Durability is lower than " + std::to_string(limit) +
                "%."));
            return false;
        }
        sea_strategy(3, 10 + 2 * level);
        return true;
    }
    if (key == "US_SEWING3" || key == "US_FOUNDRY3")
        return rapid_repair(key == "US_SEWING3" ? 3 : 0, item_view, item_index);
    send(protocol::system_message(
        data.text("skill.notImplemented", "That special skill has no effect on this server yet.")));
    return false;
}
} // namespace vco::game
