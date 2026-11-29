#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
void Player::attack(const Json &definition, Monster &state) {
    auto &rules = data.rules["Combat"];
    auto at = motion.now();
    float reach =
        rules[properties.value("FightSkill", std::string{}) == "SKILL_SHOT" ? "RangedReach" : "MeleeReach"];
    if (sea || properties.value("HP", 0) <= 0 || definition["Scene"] != scene ||
        std::hypot(at.x - state.x, at.z - state.z) > reach)
        return;
    auto now = Clock::now();
    if (now < next_attack || combat_target != definition["Id"] || state.dead)
        return;
    std::string fight = properties.value("FightSkill", std::string("SKILL_HAND"));
    next_attack =
        now + std::chrono::milliseconds(std::max(250, rules["AttackMilliseconds"].value(fight, 700)));
    end_state("IsUSAxe3");
    motion.face(state.x, state.z);
    play_action(data.action("307", 80), true);
    wear_equipment();
    data.world->provoke(definition, *this);
    int dodge = definition["Dodge"].get<int>() > 0
                    ? definition["Dodge"].get<int>()
                    : rules["MonsterDodgeBase"].get<int>() +
                          rules["MonsterRatingPerTier"].get<int>() * definition["Level"].get<int>();
    dodge = reduced(dodge, state.weakened_by("Dodge"));
    if (!state_active("IsUSShot4") && !hits(data, properties.value("HitRatio", 0), dodge)) {
        auto packet = protocol::floating_text(definition["Id"], "Miss", 0xffffff);
        send(packet);
        data.world->emit(scene, packet, this);
        return;
    }
    int defence = reduced(definition["Defence"], state.weakened_by("DF"));
    int dealt = damage(data, properties.value("AT", 1), defence);
    std::uint32_t color = 0xffff00;
    if (fight == "SKILL_SWORD" && !state_active("IsUSSword3") &&
        data.chance(rules["PassiveChancePercentPerLevel"].get<int>() * unique("US_SWORD2"))) {
        dealt = std::max(1, dealt * rules["CriticalDamagePercent"].get<int>() / 100);
        color = 0xff8000;
    }
    if (!wound(definition, state, dealt, color))
        return;
    std::string second = fight == "SKILL_FALCHION" ? "US_FALCHION2" : fight == "SKILL_SHOT" ? "US_SHOT2" : "";
    if (!second.empty() && data.chance(rules["PassiveChancePercentPerLevel"].get<int>() * unique(second)))
        wound(definition, state, damage(data, properties.value("AT", 1), defence, rules["SecondHitPercent"]),
              0xff8000);
}
bool Player::wound(const Json &definition, Monster &state, int amount, std::uint32_t color) {
    if (state.dead)
        return false;
    auto &skills = data.rules["Skills"];
    int points = std::min(amount, std::max(0, state.hp)) * (definition["Level"].get<int>() + 1);
    std::int64_t experience = std::int64_t(points) * skills["CombatExperiencePerDamage"].get<int>();
    std::string fight = properties.value("FightSkill", std::string("SKILL_HAND"));
    gain_skill(fight, experience);
    if (fight != "SKILL_HAND")
        gain_skill("SKILL_HAND", experience * skills["BareHandedSharePercent"].get<int>() / 100);
    state.hp -= amount;
    auto at = motion.now();
    int id = definition["Id"];
    auto packet = protocol::floating_text(id, damage_text(amount), color, "wound", at.x, height, at.z);
    send(packet);
    data.world->emit(scene, packet, this);
    if (state.hp > 0) {
        auto hp = data.packets.properties(
            id,
            Json{{"HP", state.hp}, {"RatioHP", 100 * state.hp / std::max(1, definition["Hp"].get<int>())}});
        send(hp);
        data.world->emit(scene, hp, this);
        return true;
    }
    data.world->stop(definition, state);
    state.dead = true;
    state.target.clear();
    if (combat_target == id)
        cancel_interaction();
    auto remove = protocol::Writer(8).u32(id).u32(0).data;
    send(remove);
    data.world->emit(scene, remove, this);
    auto &c = character();
    int gold = definition["Gold"];
    if (gold > 0) {
        c["Money"] = std::min<std::int64_t>(data.rules["Economy"]["SilverCap"].get<std::int64_t>(),
                                            std::int64_t(c.value("Money", 0)) + gold);
        set("Money", c["Money"]);
    }
    send(protocol::system_message(
        data.text(gold > 0 ? "combat.victoryLoot" : "combat.victory",
                  gold > 0 ? "You defeated the {0} and found {1} silver coins." : "You defeated the {0}.",
                  {definition["Name"], std::to_string(gold)})));
    std::string loot = definition["LootTable"];
    if (data.resources["LootTables"].contains(loot))
        for (auto &drop : data.resources["LootTables"][loot])
            if (data.chance(drop["ChancePercent"])) {
                std::string name = drop["Item"];
                std::int64_t count =
                    std::int64_t(c["PendingLoot"].value(name, 0)) + drop["Amount"].get<int>();
                if (count > 2147483647)
                    throw std::overflow_error("Pending loot amount overflow");
                c["PendingLoot"][name] = count;
            }
    claim_loot();
    data.world->schedule_respawn(definition);
    count_kill(id, definition["Name"]);
    dirty = true;
    return false;
}
void Player::take_monster_hit(const Json &definition, Monster &state) {
    auto at = motion.now();
    auto &rules = data.rules["Combat"];
    if (sea || properties.value("HP", 0) <= 0 || definition["Scene"] != scene ||
        std::hypot(at.x - state.x, at.z - state.z) > rules["MonsterReach"].get<float>())
        return;
    attacked_at = Clock::now();
    auto swing = protocol::play_action(definition["Id"], data.action("307", 80), true);
    send(swing);
    data.world->emit(scene, swing, this);
    int hit = definition["Hit"].get<int>() > 0
                  ? definition["Hit"].get<int>()
                  : rules["MonsterHitBase"].get<int>() +
                        rules["MonsterRatingPerTier"].get<int>() * definition["Level"].get<int>();
    if (!hits(data, reduced(hit, state.weakened_by("Hit")), properties.value("DodgeRatio", 0))) {
        send(protocol::floating_text(1, "Miss", 0xffffff));
        data.world->emit(scene, protocol::floating_text(object, "Miss", 0xffffff), this);
        return;
    }
    int taken = damage(data, definition["Attack"], properties.value("DF", 0));
    if (properties.value("FightSkill", std::string{}) == "SKILL_AXE" &&
        data.chance(rules["PassiveChancePercentPerLevel"].get<int>() * unique("US_AXE2")))
        taken = std::max(1, taken * rules["BlockDamagePercent"].get<int>() / 100);
    send(
        protocol::floating_text(1, damage_text(taken), 0xff0000, "wound", state.x, definition["Y"], state.z));
    data.world->emit(scene,
                     protocol::floating_text(object, damage_text(taken), 0xff0000, "wound", state.x,
                                             definition["Y"], state.z),
                     this);
    int hp = properties.value("HP", 0) - taken;
    if (hp > 0) {
        set("HP", hp);
        set("RatioHP", 100 * hp / std::max(1, properties.value("MaxHP", 100)));
        if (state_active("IsUSFalchion4") && !state.dead)
            wound(definition, state,
                  damage(data, properties.value("AT", 1),
                         reduced(definition["Defence"], state.weakened_by("DF")),
                         rules["CounterDamagePercent"]),
                  0xff8000);
        return;
    }
    state.target.clear();
    cancel_interaction();
    int reputation = character().value("Reputation", 0);
    character()["Reputation"] =
        reputation -
        int(std::int64_t(reputation) *
            std::clamp(data.rules["Character"]["DeathReputationLossPercent"].get<int>(), 0, 100) / 100);
    set("Credit", character()["Reputation"]);
    set("HP", properties["MaxHP"]);
    send(protocol::system_message(
        data.text("combat.knockedOut", "You were knocked out and wake up in your home port.")));
    travel(data.config["World"]["StartScene"],
           {data.config["World"]["StartX"], data.config["World"]["StartY"], data.config["World"]["StartZ"]});
}
} // namespace vco::game
