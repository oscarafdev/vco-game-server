#include "vco/social/state.hpp"
namespace vco::social {
Json State::profiles() const {
    Json result = Json::object();
    for (auto &[sid, member] : members_) {
        (void)sid;
        result[member.name()] = member.profile;
    }
    return result;
}
Json State::team_context(const std::string &session) const {
    Json result = {{"TeamLeader", false}, {"Supporters", Json::array()}};
    auto found = members_.find(session);
    if (found == members_.end() || !found->second.team)
        return result;
    auto &team = teams_.at(found->second.team);
    result["TeamLeader"] = !team.members.empty() && team.members.front() == session;
    for (auto &sid : team.members)
        if (sid != session)
            result["Supporters"].push_back(members_.at(sid).name());
    return result;
}
} // namespace vco::social
