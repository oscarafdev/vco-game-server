#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
bool Player::strike_stunt(int level, const std::string &target_state, const std::string &weakens, int count,
                          int percent, bool ignore_defence) {
    const Json *target = skill_target();
    if (!target) {
        send(protocol::system_message(data.text("combat.noEnemyInReach", "There is no enemy within reach.")));
        return false;
    }
    auto &state = data.world->monster(*target);
    auto &rules = data.rules["Combat"];
    data.world->provoke(*target, *this);
    auto until = Clock::now() + std::chrono::seconds(rules["StuntSeconds"].get<int>());
    if (!weakens.empty())
        state.weakened[weakens] = {rules["DebuffPercentPerLevel"].get<int>() * level, until};
    if (!target_state.empty() && data.packets.has(target_state)) {
        state.visual_states[target_state] = until;
        auto packet = data.packets.properties((*target)["Id"], Json{{target_state, 1}});
        send(packet);
        data.world->emit(scene, packet, this);
    }
    play_action(data.action("307", 80), true);
    for (int hit = 0; hit < count; ++hit) {
        int defence = ignore_defence ? 0 : reduced((*target)["Defence"], state.weakened_by("DF"));
        if (!wound(*target, state, damage(data, properties.value("AT", 1), defence, percent), 0xff8000))
            break;
    }
    return true;
}
bool Player::rapid_repair(int kind, int item_view, int item_index) {
    auto before = character();
    bool repaired = false;
    auto &worn = character()["Bags"]["4"];
    for (auto it = worn.begin(); it != worn.end(); ++it) {
        auto &item = it.value();
        std::string name = item["Name"];
        if (!data.catalog.contains(name))
            continue;
        int item_kind = data.catalog[name].value("Kind", 0);
        if (data.catalog[name].value("DFGMax", 0) <= 0 || item.value("WearLoss", 0) <= 0 ||
            (kind == 3 ? item_kind != 3 : item_kind < 5 || item_kind > 8) ||
            (item_view == 4 && std::stoi(it.key()) != item_index))
            continue;
        item["WearLoss"] = 0;
        repaired = true;
    }
    if (!repaired) {
        send(protocol::system_message(
            data.text("repair.nothingToRepair", "Nothing you are wearing needs that repair.")));
        return false;
    }
    sync_inventory(before);
    send(protocol::system_message(data.text("repair.asGoodAsNew", "Your equipment is as good as new.")));
    dirty = true;
    return true;
}
} // namespace vco::game
