#pragma once
#include "vco/protocol/packets.hpp"
#include <chrono>
#include <functional>
#include <map>
namespace vco::social {
using Clock = std::chrono::steady_clock;
struct Member {
    Json profile;
    int team = 0;
    std::string inviter;
    Clock::time_point invited{};
    std::map<std::string, Clock::time_point> chat_at;
    std::string name() const {
        return profile.at("Name");
    }
};
struct Team {
    int id = 0, mode = 0;
    std::vector<std::string> members;
};
// The social process owns this state; world actors exchange profiles and typed notifications only.
class State {
    const protocol::Packets &packets_;
    Json rules_;
    std::map<std::string, Member> members_;
    std::map<int, Team> teams_;
    int next_team_ = 0;
    void packet(const std::string &session, Bytes body);
    void properties(const std::string &session, Json values);
    void say(const std::string &session, const std::string &text);
    void notify_friends(const std::string &name, const std::string &gone = {});
    void part(const std::string &session, bool connected);
    void remove_member(Team &team, const std::string &session, bool connected);
    void publish_team(const Team &team);
    void tell_team(const Team &team, const std::string &text);
    std::string pending_inviter(Member &member);

  public:
    std::function<void(const std::string &, Json)> emit;
    State(const protocol::Packets &packets, Json rules) : packets_(packets), rules_(std::move(rules)) {}
    void join(const std::string &session, Json profile, bool replay_state = false);
    void leave(const std::string &session);
    Member *member(const std::string &session);
    std::string by_name(const std::string &name) const;
    Json profiles() const;
    Json team_context(const std::string &session) const;
    bool command(const std::string &session, const std::vector<std::string> &words);
    void friend_tables(const std::string &session, const std::string &gone = {});
    bool chat_allowed(const std::string &session, const std::string &channel, std::string &text);
    void chat(const std::string &session, int channel, std::string text, const std::string &recipient = {});
    void invite(const std::string &session, const std::string &name);
    void answer(const std::string &session, bool accepted);
    void leave_team(const std::string &session);
    void kick(const std::string &session, const std::string &name);
    void ocean_mode(const std::string &session, int mode);
};
} // namespace vco::social
