#include "vco/social/state.hpp"
namespace vco::social {
void State::publish_team(const Team &team) {
    Json rows = Json::array();
    for (auto &sid : team.members) {
        auto p = member(sid);
        if (!p)
            throw std::runtime_error("Social team member missing");
        auto object = std::to_string(p->profile["Object"].get<int>());
        object += ".0";
        rows.push_back({p->name(), p->profile["Photo"], object});
    }
    for (auto &sid : team.members) {
        packet(sid, packets_.table_clear("Team"));
        packet(sid, packets_.table_rows("Team", rows));
    }
}
void State::tell_team(const Team &team, const std::string &text) {
    for (auto &sid : team.members)
        say(sid, text);
}
void State::part(const std::string &session, bool connected) {
    auto p = member(session);
    if (!p)
        return;
    p->team = 0;
    if (connected) {
        properties(session, Json{{"TeamNum", 0}, {"TeamOceanMode", 0}});
        packet(session, packets_.table_clear("Team"));
    }
}
void State::remove_member(Team &team, const std::string &session, bool connected) {
    auto leader = team.members.front();
    team.members.erase(std::remove(team.members.begin(), team.members.end(), session), team.members.end());
    part(session, connected);
    if (team.members.size() <= 1) {
        for (auto &sid : team.members) {
            part(sid, true);
            say(sid, "The team has been disbanded.");
        }
        teams_.erase(team.id);
        return;
    }
    publish_team(team);
    if (team.members.front() != leader)
        tell_team(team, member(team.members.front())->name() + " is now the team leader.");
}
void State::leave_team(const std::string &session) {
    auto p = member(session);
    if (!p)
        return;
    if (!p->team) {
        say(session, "You are not in a team.");
        return;
    }
    auto id = p->team;
    auto name = p->name();
    remove_member(teams_.at(id), session, true);
    say(session, "You left the team.");
    if (teams_.contains(id))
        tell_team(teams_.at(id), name + " left the team.");
}
void State::kick(const std::string &session, const std::string &name) {
    auto leader = member(session);
    if (!leader)
        return;
    if (!leader->team) {
        say(session, "You are not in a team.");
        return;
    }
    if (protocol::equal_text(name, leader->name())) {
        leave_team(session);
        return;
    }
    auto id = leader->team;
    auto &team = teams_.at(id);
    if (team.members.front() != session) {
        say(session, "Only the team leader can remove members.");
        return;
    }
    auto target = std::find_if(team.members.begin(), team.members.end(),
                               [&](auto &sid) { return protocol::equal_text(member(sid)->name(), name); });
    if (target == team.members.end()) {
        say(session, name + " is not in your team.");
        return;
    }
    auto sid = *target;
    auto actual = member(sid)->name();
    remove_member(team, sid, true);
    say(sid, "You were removed from the team.");
    if (teams_.contains(id))
        tell_team(teams_.at(id), actual + " was removed from the team.");
}
void State::ocean_mode(const std::string &session, int mode) {
    auto p = member(session);
    if (!p || !p->team || mode < 0 || mode >= rules_["OceanModes"].get<int>())
        return;
    auto &team = teams_.at(p->team);
    if (team.members.front() != session) {
        say(session, "Only the team leader can change the sailing mode.");
        properties(session, Json{{"TeamOceanMode", team.mode}});
        return;
    }
    team.mode = mode;
    for (auto &sid : team.members)
        properties(sid, Json{{"TeamOceanMode", mode}});
}
} // namespace vco::social
