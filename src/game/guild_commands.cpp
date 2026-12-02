#include "vco/game/player.hpp"
#include "vco/game/client_diagnostics.hpp"
namespace vco::game {
Json Player::guild_context() const {
    int highest = 0;
    for (auto &skill : character().at("Skills"))
        highest = std::max(highest, skill.at("Level").get<int>());
    for (auto &level : character().at("LearnedSkills"))
        highest = std::max(highest, level.get<int>());
    return {{"Founding", guild_founding}, {"Money", character().at("Money")}, {"HighestSkill", highest}};
}
bool Player::guild_command(const std::vector<std::string> &words) {
    static const std::set<std::string> commands{"CreateCons",
                                                "JoinCons",
                                                "ProcessConsApply",
                                                "ConsFireOut",
                                                "ConsQuit",
                                                "ConsDismiss",
                                                "CloseConsApply",
                                                "SetConsTenet",
                                                "SetConsDuty",
                                                "TransferConsProffer",
                                                "ApplyConsDept",
                                                "CreateConsDept",
                                                "SetConsDept",
                                                "CloseConsDept",
                                                "ConsRelationCmd",
                                                "ChangeConsWarState",
                                                "BeforeConsBid",
                                                "ReferConsTaskItem",
                                                "c6",
                                                "c7",
                                                "c8",
                                                "c9"};
    if (words.empty() || !commands.contains(words[0]))
        return false;
    if (words[0] == "CreateCons" && !require_npc_service("Guild"))
        return true;
    if (guild_action)
        guild_action({{"op", "guild-command"}, {"words", words}, {"context", guild_context()}});
    else
        send(protocol::system_message(data.text("guild.unavailable", "The guild service is unavailable.")));
    return true;
}
void Player::guild_option(int npc, int option) {
    if (npc != talking || !require_npc_service("Guild"))
        return;
    if (guild_action)
        guild_action(
            {{"op", "guild-option"}, {"target", npc}, {"option", option}, {"context", guild_context()}});
    else
        send(protocol::system_message(data.text("guild.unavailable", "The guild service is unavailable.")));
}
void Player::apply_social(const Json &event) {
    if (!event.contains("GuildFounding") && !event.contains("Guild") && !event.contains("properties") &&
        !event.contains("packets"))
        report_client_gap(*this, "event", "social", "unhandled", {{"Event", event}});
    if (event.contains("npc") && (event.at("npc") != talking || !require_npc_service("Guild")))
        return;
    if (event.contains("GuildFounding"))
        guild_founding = event.at("GuildFounding");
    if (event.contains("Guild") && event.at("Guild") != character().value("Guild", std::string{})) {
        character()["Guild"] = event.at("Guild");
        dirty = true;
    }
    if (event.contains("properties"))
        for (auto &[key, value] : event.at("properties").items())
            if (data.packets.has(key) && (!properties.contains(key) || properties.at(key) != value))
                set(key, value);
    if (event.contains("packets"))
        for (auto &packet : event.at("packets"))
            send(bytes(packet));
}
} // namespace vco::game
