#include "vco/game/guild_commit.hpp"
#include "vco/social/guild_projection.hpp"
namespace vco::game {
void commit_guild_plan(const std::shared_ptr<Player> &player, const Json &result, GuildFinish finish) {
    const auto &source = result.at("actor");
    auto owner = source.at("owner").get<std::string>();
    auto release = [finish, owner](std::function<void(Json)> complete) {
        finish(owner, std::move(complete));
    };
    int fee = result.at("fee");
    bool consume = result.at("consumeFounding");
    bool valid =
        source.at("account") == "social:guilds" && owner.starts_with("reservation/") &&
        source.at("revision").is_number_integer() && source.at("revision").get<std::int64_t>() >= 0 &&
        source.at("document").at("Characters").is_array() && source.at("document").at("Characters").empty() &&
        source.at("document").at("Guilds").is_array() && fee >= 0 &&
        (consume ? fee == player->data.rules.at("Guild").at("CreationFee").get<int>() : fee == 0);
    if (!valid || player->leaving || !player->fault.empty()) {
        release([](Json) {});
        return;
    }
    auto remote = std::make_shared<AccountActor>();
    remote->account = source.at("account");
    remote->session = owner;
    remote->revision = source.at("revision");
    remote->document = source.at("document");
    ActorOperation operation{
        {player, remote},
        "guild-command",
        [player, remote, fee, consume] {
            if (consume && (!player->guild_founding ||
                            player->guild_context().at("HighestSkill").get<int>() <
                                player->data.rules.at("Guild").at("FounderSkillLevel").get<int>()))
                return false;
            int available = player->character().at("Money");
            if (available < fee) {
                player->send(protocol::system_message("Founding a guild costs " + std::to_string(fee) +
                                                      " silver coins. You carry only " +
                                                      std::to_string(available) + "."));
                return false;
            }
            if (fee) {
                player->character()["Money"] = available - fee;
                player->set("Money", available - fee);
            }
            auto own = vco::social::guild_membership(remote->document, player->character().at("Name"));
            player->character()["Guild"] = own.guild ? own.guild->at("Name") : Json("");
            if (consume)
                player->guild_founding = false;
            return true;
        },
        [player, release](bool success) {
            release([player, success](Json result) {
                if (success && (!result.value("ok", false) || !result.value("committed", false)))
                    player->fault = "Guild coordinator acknowledgement was lost or rejected";
            });
        }};
    if (!player->transact || !player->transact(std::move(operation))) {
        release([](Json) {});
        if (!player->leaving)
            player->send(protocol::system_message(player->data.text(
                "guild.commandFailed", "The guild command could not be completed. Try again.")));
    }
}
} // namespace vco::game
