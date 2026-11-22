#include "vco/social/session_handoffs.hpp"
#include "vco/game/data.hpp"
namespace vco::social {
bool SessionHandoffs::pending(const std::string &session, const std::string &owner, Time now) {
    auto it = tickets_.find(session);
    if (it == tickets_.end())
        return false;
    if (now >= it->second.expires) {
        tickets_.erase(it);
        return false;
    }
    return it->second.owner == owner;
}
std::string SessionHandoffs::prepare(const std::string &session, const std::string &owner, Time now) {
    if (session.empty() || owner.empty())
        return {};
    if (pending(session, owner, now))
        return tickets_.at(session).value;
    if (tickets_.contains(session))
        return {};
    auto token = game::uuid();
    tickets_[session] = {owner, token, now + std::chrono::seconds(15)};
    return token;
}
bool SessionHandoffs::accept(const std::string &session, const std::string &ticket,
                             const std::string &current_owner, Time now) {
    if (ticket.empty() || !pending(session, current_owner, now))
        return false;
    auto it = tickets_.find(session);
    if (it->second.value != ticket)
        return false;
    tickets_.erase(it);
    return true;
}
void SessionHandoffs::cancel(const std::string &session, const std::string &owner) {
    auto it = tickets_.find(session);
    if (it != tickets_.end() && it->second.owner == owner)
        tickets_.erase(it);
}
} // namespace vco::social
