#include "vco/social/state.hpp"
#include <set>
namespace vco::social {
namespace {
bool listed(const Json &names, const std::string &name) {
    return std::any_of(names.begin(), names.end(), [&](auto &entry) {
        return protocol::equal_text(entry.template get<std::string>(), name);
    });
}
} // namespace
Member *State::member(const std::string &session) {
    auto found = members_.find(session);
    return found == members_.end() ? nullptr : &found->second;
}
std::string State::by_name(const std::string &name) const {
    for (auto &[sid, entry] : members_)
        if (protocol::equal_text(entry.name(), name))
            return sid;
    return {};
}
void State::packet(const std::string &session, Bytes body) {
    if (emit)
        emit(session, Json{{"packets", Json::array({Json::binary(body)})}});
}
void State::properties(const std::string &session, Json values) {
    if (emit)
        emit(session, Json{{"properties", std::move(values)}});
}
void State::say(const std::string &session, const std::string &text) {
    packet(session, protocol::system_message(text));
}
void State::join(const std::string &session, Json profile, bool replay_state) {
    auto [it, created] = members_.try_emplace(session);
    auto &entry = it->second;
    entry.profile = std::move(profile);
    properties(session, Json{{"EnableTeam", entry.profile.value("EnableTeam", 1)}});
    if (created || replay_state)
        properties(session, Json{{"TeamNum", entry.team},
                                 {"TeamOceanMode", entry.team ? teams_.at(entry.team).mode : 0}});
    friend_tables(session);
    notify_friends(entry.name());
    if (entry.team)
        publish_team(teams_.at(entry.team));
    else
        packet(session, packets_.table_clear("Team"));
}
void State::leave(const std::string &session) {
    auto p = member(session);
    if (!p)
        return;
    auto name = p->name();
    for (auto &[sid, other] : members_) {
        (void)sid;
        if (other.inviter == session)
            other.inviter.clear();
    }
    if (p->team) {
        auto id = p->team;
        auto text = name + " left the team.";
        remove_member(teams_.at(id), session, false);
        if (teams_.contains(id))
            tell_team(teams_.at(id), text);
    }
    notify_friends(name, session);
    members_.erase(session);
}
void State::friend_tables(const std::string &session, const std::string &gone) {
    auto p = member(session);
    if (!p)
        return;
    auto &profile = p->profile;
    std::set<std::string> names;
    for (auto field : {"Friends", "Blacklist"})
        for (auto &name : profile[field])
            names.insert(name.get<std::string>());
    Json rows = Json::array(), blocked = Json::array();
    for (auto &name : names) {
        auto sid = by_name(name);
        int state = !sid.empty() && sid != gone ? rules_["FriendOnline"].get<int>() : 0;
        if (std::find(profile["Friends"].begin(), profile["Friends"].end(), name) != profile["Friends"].end())
            state |= rules_["FriendListed"].get<int>();
        if (std::find(profile["Blacklist"].begin(), profile["Blacklist"].end(), name) !=
            profile["Blacklist"].end())
            state |= rules_["FriendBlocked"].get<int>();
        rows.push_back({name, state});
    }
    for (auto &name : profile["Blacklist"])
        blocked.push_back({name});
    packet(session, packets_.table_clear("Friends"));
    if (!rows.empty())
        packet(session, packets_.table_rows("Friends", rows));
    packet(session, packets_.table_clear("Blacklist"));
    if (!blocked.empty())
        packet(session, packets_.table_rows("Blacklist", blocked));
}
void State::notify_friends(const std::string &name, const std::string &gone) {
    for (auto &[sid, p] : members_)
        if (sid != gone && (listed(p.profile["Friends"], name) || listed(p.profile["Blacklist"], name)))
            friend_tables(sid, gone);
}
} // namespace vco::social
