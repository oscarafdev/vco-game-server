#include "vco/game/player.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void Player::lose_ship(const std::string &enemy) {
    if (sea_sunk)
        return;
    auto &c = character();
    auto &rules = data.sea_data["Rules"];
    data.sea_world->forget(*this);
    if (!c["Prologue"].is_null() && c["Prologue"]["Step"] == "Battle" &&
        scene == data.prologue["BattleScene"] &&
        (protocol::client_variant(data.config) != protocol::ClientVariant::BountyBay ||
         data.scene(data.prologue["HighSeasScene"]).exists)) {
        c["ShipHull"] = std::clamp(rules["SunkDurability"].get<int>(), 1, ship_max("Hull"));
        if (rules["LoseCannonsOnSinking"].get<bool>())
            c["CannonsLeft"] = c["CannonsRight"] = 0;
        c["Prologue"]["Step"] = "HighSeas";
        auto at = data.prologue["HighSeasSpawn"];
        travel(data.prologue["HighSeasScene"], {at[0], at[1], at[2]});
        prologue_state();
        send(protocol::system_message(
            "Tu barco ha sido rescatado. Continúa hasta el puerto para entregar la carta.", 1));
        return;
    }
    sea_sunk = true;
    c["ShipHull"] = std::clamp(rules["SunkDurability"].get<int>(), 0, ship_max("Hull"));
    if (rules["LoseCannonsOnSinking"].get<bool>())
        c["CannonsLeft"] = c["CannonsRight"] = 0;
    c["ShipRecovery"] = {{"PortScene", c.value("LastPort", 0) != 0 ? c["LastPort"] : rules["PortScene"]},
                         {"ReputationLossPercent", rules["SinkReputationLossPercent"]},
                         {"CannonsLost", rules["LoseCannonsOnSinking"]}};
    dirty = true;
    auto update = data.packets.known(Json{{"Dead", 1}, {"RatioShipHP", 0}});
    send(data.packets.properties(1, update));
    data.world->emit(scene, data.packets.properties(object, update), this);
    send(protocol::system_message("Your ship was sunk by the " + enemy + "."));
    auto epoch = ++recovery_epoch;
    std::weak_ptr<Player> weak = data.world->player(session);
    data.sea_world->later(
        4,
        [weak, epoch] {
            auto player = weak.lock();
            if (!player || player->leaving || player->recovery_epoch != epoch ||
                player->character()["ShipRecovery"].is_null())
                return;
            int port = player->character()["ShipRecovery"]["PortScene"];
            if (!player->data.scene(port).exists)
                port = player->data.config["World"]["StartScene"];
            auto position = player->data.navigation(port)
                                ? player->data.navigation(port)->spawn().value_or(Vec3{})
                                : Vec3{};
            if (port == player->data.config["World"]["StartScene"])
                position = {player->data.config["World"]["StartX"], player->data.config["World"]["StartY"],
                            player->data.config["World"]["StartZ"]};
            player->travel(port, position);
            player->complete_ship_recovery();
        },
        weak);
}
void Player::complete_ship_recovery() {
    auto &c = character();
    if (c["ShipRecovery"].is_null())
        return;
    auto recovery = c["ShipRecovery"];
    sea_sunk = false;
    force_land = false;
    ship_hull(c["ShipHull"]);
    int reputation = c.value("Reputation", 0);
    int lost = int(std::int64_t(reputation) *
                   std::clamp(recovery["ReputationLossPercent"].get<int>(), 0, 100) / 100);
    c["Reputation"] = reputation - lost;
    set("Credit", c["Reputation"]);
    if (lost > 0)
        send(protocol::system_message("Your reputation falls by " + std::to_string(lost) + "."));
    c["ShipRecovery"] = nullptr;
    checkpoint();
    send(protocol::system_message(
        recovery["CannonsLost"].get<bool>()
            ? "You were brought back to the last port you visited. Your ship was saved but her durability "
              "dropped to 1 and her mounted cannons were lost. Have her repaired before you sail off."
            : "You were brought back to the last port you visited. Your ship was saved but her durability "
              "dropped to 1. Have her repaired before you sail off."));
}
} // namespace vco::game
