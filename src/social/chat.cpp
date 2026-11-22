#include "vco/game/command_arguments.hpp"
#include "vco/social/state.hpp"
namespace vco::social {
bool State::chat_allowed(const std::string &session, const std::string &channel, std::string &text) {
    auto p = member(session);
    if (!p)
        return false;
    auto clipped = protocol::truncate_latin1(text, rules_["ChatLength"]);
    if (clipped != text) {
        text = std::move(clipped);
        packet(session, protocol::system_message(
                            "You can only enter " + std::to_string(rules_["ChatLength"].get<int>()) +
                                " letters in the Chat Text Box, so your message was shortened.",
                            1));
    }
    if (!rules_["Intervals"].contains(channel))
        return true;
    auto rule = rules_["Intervals"][channel];
    int interval = rule["Milliseconds"], slack = rules_["ChatSlack"];
    auto now = Clock::now();
    auto last = p->chat_at.find(channel);
    if (last != p->chat_at.end()) {
        auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(now - last->second).count();
        if (elapsed < interval - slack) {
            auto wait = (interval - elapsed + 999) / 1000;
            auto message = "In the " + rule["Label"].get<std::string>() +
                           " channel, messages can be sent at intervals of " +
                           std::to_string(interval / 1000) + " seconds. Please wait " + std::to_string(wait) +
                           " more second" + (wait == 1 ? "" : "s") + " to speak.";
            packet(session, protocol::system_message(message, 1));
            return false;
        }
    }
    p->chat_at[channel] = now;
    return true;
}
void State::chat(const std::string &session, int channel, std::string text, const std::string &recipient) {
    auto from = member(session);
    if (!from)
        return;
    auto limit = channel == 0   ? "say"
                 : channel == 1 ? "team"
                 : channel == 2 ? "city"
                 : channel == 5 ? "whisper"
                                : "world";
    if (!chat_allowed(session, limit, text))
        return;
    auto title = from->profile.value("ChatTitle", std::string("-"));
    if (channel == 5) {
        auto sid = by_name(recipient);
        auto target = member(sid);
        if (!target) {
            say(session, recipient + " is not online.");
            return;
        }
        auto &blocked = target->profile["Blacklist"];
        if (std::none_of(blocked.begin(), blocked.end(), [&](auto &name) {
                return protocol::equal_text(name.template get<std::string>(), from->name());
            }))
            packet(sid, protocol::channel_chat(5, from->name(), title, text));
        packet(session, protocol::whisper_echo(target->name(), text));
        return;
    }
    if (channel == 1) {
        if (!from->team) {
            say(session, "You are not in a team.");
            return;
        }
        for (auto &sid : teams_.at(from->team).members)
            packet(sid, protocol::channel_chat(1, from->name(), title, text));
        return;
    }
    if (channel != 0 && channel != 2 && channel != 4)
        return;
    for (auto &[sid, target] : members_) {
        if (channel == 0) {
            if (target.profile["Scene"] == from->profile["Scene"])
                packet(sid, protocol::Writer(0x13)
                                .u32(sid == session ? 1 : from->profile["Object"].get<int>())
                                .cstring(text)
                                .data);
        } else
            packet(sid, protocol::channel_chat(channel, from->name(), title, text));
    }
}
bool State::command(const std::string &session, const std::vector<std::string> &words) {
    auto p = member(session);
    if (!p || words.empty())
        return false;
    auto &name = words[0];
    auto join = [&](std::size_t begin) {
        std::string text;
        for (auto i = begin; i < words.size(); ++i) {
            if (i > begin)
                text += ' ';
            text += words[i];
        }
        return text;
    };
    if (name == "GetPlayerInfo") {
        auto wanted = words.size() > 1 ? words[1] : p->name();
        auto other = member(by_name(wanted));
        if (!other)
            packet(session, protocol::player_info(wanted, 0, "-", "-", "-"));
        else
            packet(session, protocol::player_info(other->name(), other->profile.value("Photo", 0),
                                                  other->profile.value("Title", std::string{}).empty()
                                                      ? "-"
                                                      : other->profile["Title"].get<std::string>(),
                                                  std::to_string(other->profile.value("Skills", 0)),
                                                  other->profile.value("Country", std::string("-"))));
        return true;
    }
    if ((name == "c1" || name == "c2" || name == "c4") && words.size() >= 2) {
        chat(session, std::stoi(name.substr(1)), join(1));
        return true;
    }
    if (name == "c5" && words.size() >= 3) {
        chat(session, 5, join(2), words[1]);
        return true;
    }
    if ((name == "TeamInvite" || name == "TeamObj") && words.size() == 2) {
        invite(session, words[1]);
        return true;
    }
    if (name == "KickOut" && words.size() == 2) {
        kick(session, words[1]);
        return true;
    }
    if (name == "FallOut") {
        leave_team(session);
        return true;
    }
    if (name == "ChangeTeamOceanMode" && words.size() == 2) {
        auto mode = game::integer_argument(words[1]);
        if (!mode)
            return false;
        ocean_mode(session, *mode);
        return true;
    }
    if (name == rules_["RequestKind"] && words.size() == 2 && (words[1] == "0" || words[1] == "1")) {
        answer(session, words[1] == "1");
        return true;
    }
    return false;
}
} // namespace vco::social
