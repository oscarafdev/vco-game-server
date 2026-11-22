#include "vco/social/state.hpp"
namespace vco::social {
std::string State::pending_inviter(Member &invitee) {
    if (!member(invitee.inviter))
        return {};
    if (Clock::now() - invitee.invited > std::chrono::seconds(rules_["InviteSeconds"].get<int>()))
        return {};
    return invitee.inviter;
}
void State::invite(const std::string &session, const std::string &name) {
    auto inviter = member(session);
    if (!inviter)
        return;
    auto target_id = by_name(name);
    auto target = member(target_id);
    if (!target) {
        say(session, name + " is not online.");
        return;
    }
    if (target == inviter) {
        say(session, "You cannot invite yourself.");
        return;
    }
    Team *team = inviter->team ? &teams_.at(inviter->team) : nullptr;
    if (team && team->members.front() != session) {
        say(session, "Only the team leader can invite players.");
        return;
    }
    if (team && team->members.size() >= rules_["MaxMembers"].get<std::size_t>()) {
        say(session, "The team is full.");
        return;
    }
    if (target->team) {
        say(session, target->name() + " is already in a team.");
        return;
    }
    if (!target->profile.value("EnableTeam", 1)) {
        say(session, target->name() + " refuses team invitations.");
        return;
    }
    auto pending = pending_inviter(*target);
    if (!pending.empty() && pending != session) {
        say(session, target->name() + " is answering another invitation.");
        return;
    }
    target->inviter = session;
    target->invited = Clock::now();
    auto text = inviter->name() + " invites you to join a team.";
    if (rules_["UseRequestIcon"].get<bool>() && target->profile["Scene"] == inviter->profile["Scene"])
        packet(target_id, protocol::script("ShowRequest " + protocol::ui_token(text) + " " +
                                               protocol::ui_token(rules_["RequestKind"]),
                                           inviter->profile["Object"]));
    else
        packet(target_id, protocol::question_box(text, rules_["AcceptCommand"], rules_["DeclineCommand"]));
    say(session, "You invited " + target->name() + " to your team.");
}
void State::answer(const std::string &session, bool accepted) {
    auto invitee = member(session);
    if (!invitee)
        return;
    auto inviter_id = pending_inviter(*invitee);
    invitee->inviter.clear();
    auto inviter = member(inviter_id);
    if (!inviter) {
        if (accepted)
            say(session, "The invitation is no longer valid.");
        return;
    }
    if (!accepted) {
        say(inviter_id, invitee->name() + " declined your invitation.");
        return;
    }
    if (invitee->team) {
        say(session, "You are already in a team.");
        return;
    }
    Team *team = inviter->team ? &teams_.at(inviter->team) : nullptr;
    if (team && (team->members.front() != inviter_id ||
                 team->members.size() >= rules_["MaxMembers"].get<std::size_t>())) {
        say(session,
            team->members.front() != inviter_id ? "The invitation is no longer valid." : "The team is full.");
        return;
    }
    if (!team) {
        auto id = ++next_team_;
        teams_[id] = {id, 0, {inviter_id}};
        team = &teams_.at(id);
        inviter->team = id;
        properties(inviter_id, Json{{"TeamNum", id}, {"TeamOceanMode", team->mode}});
    }
    team->members.push_back(session);
    invitee->team = team->id;
    properties(session, Json{{"TeamNum", team->id}, {"TeamOceanMode", team->mode}});
    publish_team(*team);
    tell_team(*team, invitee->name() + " joined the team.");
}
} // namespace vco::social
