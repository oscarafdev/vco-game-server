#include "vco/social/guild_projection.hpp"
#include "vco/social/guild_service.hpp"
namespace vco::social {
void GuildService::option(const std::string &session, const Json &input, game::ActorHost::Reply reply) {
    int target = input.at("target"), option = input.at("option");
    auto player = state_->member(session);
    auto own = guild_membership(host_->document(), player->name());
    auto dialogue = [&](const std::string &text) {
        return protocol::dialogue(target,
                                  Json::array({Json::array({0, 0, text}), Json::array({2, 200, "Back"}),
                                               Json::array({2, 3, "Goodbye"})}));
    };
    Json event = {{"npc", target}, {"packets", Json::array()}};
    auto append = [&](Bytes packet) { event["packets"].push_back(Json::binary(std::move(packet))); };
    if (option == 201) {
        if (own.guild)
            append(dialogue("You already belong to the guild " + own.guild->at("Name").get<std::string>() +
                            "."));
        else {
            auto document = host_->document(), ctx = context(session, input);
            auto obstacle = GuildEngine(document, contracts_, ctx).founding_obstacle();
            if (!obstacle.empty())
                append(dialogue(obstacle));
            else {
                event["GuildFounding"] = true;
                append(protocol::guild::show_create());
            }
        }
    } else if (option == 202) {
        if (own.guild)
            append(dialogue("You already belong to the guild " + own.guild->at("Name").get<std::string>() +
                            "."));
        else
            for (auto &packet : guild_list(host_->document()))
                append(std::move(packet));
    } else {
        Json entries = Json::array();
        if (own.guild)
            entries.push_back({0, 0,
                               "You serve the guild " + own.guild->at("Name").get<std::string>() + " as " +
                                   GuildEngine::duty_name(own.member->at("Duty")) + ". It has " +
                                   std::to_string(own.guild->at("Members").size()) + " of " +
                                   std::to_string(guild_member_limit(*own.guild, contracts_)) + " members."});
        else {
            auto &rules = contracts_.at("Rules");
            auto fee = std::to_string(rules.at("CreationFee").get<int>());
            std::string supporters = rules.at("RequireSupporters").get<bool>()
                                         ? " and a team of " +
                                               std::to_string(rules.at("Supporters").get<int>()) +
                                               " supporters who belong to no guild"
                                         : "";
            entries.push_back({0, 0,
                               "Founding a guild needs a skill of Level " +
                                   std::to_string(rules.at("FounderSkillLevel").get<int>()) + ", " + fee +
                                   " silver coins" + supporters +
                                   ". You can also apply to an existing guild."});
            entries.push_back({2, 201, "Found a guild (" + fee + " silver)"});
            entries.push_back({2, 202, "Join a guild"});
        }
        entries.push_back({2, 3, "Goodbye"});
        append(protocol::dialogue(target, entries));
    }
    emit(session, std::move(event));
    reply({{"ok", true}});
}
void GuildService::chat(const std::string &session, const std::vector<std::string> &words) {
    if (words.size() < 2)
        return;
    int channel = words[0][1] - '0';
    auto player = state_->member(session);
    std::string text;
    for (std::size_t i = 1; i < words.size(); ++i) {
        if (i > 1)
            text += ' ';
        text += words[i];
    }
    const char *interval = channel == 6   ? "guild"
                           : channel == 7 ? "guildnotice"
                           : channel == 8 ? "department"
                                          : "departmentnotice";
    if (!state_->chat_allowed(session, interval, text))
        return;
    auto own = guild_membership(host_->document(), player->name());
    auto say = [&](const std::string &value) {
        emit(session, {{"packets", Json::array({Json::binary(protocol::system_message(value))})}});
    };
    if (!own.guild) {
        say("You are not in a guild.");
        return;
    }
    bool department = channel == 8 || channel == 9;
    auto division = own.member->at("Department").get<std::string>();
    if (department && division.empty()) {
        say("You are not in a guild department.");
        return;
    }
    int duty = own.member->at("Duty");
    if (channel == 7 && duty < 3) {
        say("Only the leader and vice leaders post guild bulletins.");
        return;
    }
    if (channel == 9 && duty < 2) {
        say("Only the director posts department bulletins.");
        return;
    }
    auto packet = protocol::channel_chat(channel, player->name(),
                                         player->profile.value("ChatTitle", std::string("-")), text);
    for (auto &member : own.guild->at("Members")) {
        if (department && !protocol::equal_text(member.at("Department"), division))
            continue;
        auto sid = state_->by_name(member.at("Name"));
        if (!sid.empty())
            emit(sid, {{"packets", Json::array({Json::binary(packet)})}});
    }
}
} // namespace vco::social
