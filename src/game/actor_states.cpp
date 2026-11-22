#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
void Player::start_state(const std::string &name, int seconds) {
    states[name] = Clock::now() + std::chrono::seconds(seconds);
    if (data.packets.has(name))
        set(name, 1);
    if (name == "IsUSSword3" || name == "IsUSFalchion3" || name == "IsUSAxe3")
        refresh_stats();
}
bool Player::state_active(const std::string &name) const {
    auto found = states.find(name);
    return found != states.end() && found->second > Clock::now();
}
void Player::end_state(const std::string &name) {
    if (!states.erase(name))
        return;
    if (data.packets.has(name))
        set(name, 0);
    if (name == "IsUSSword3" || name == "IsUSFalchion3" || name == "IsUSAxe3")
        refresh_stats();
}
bool Player::scene_locked() {
    if (attacked_at == Clock::time_point{})
        return false;
    auto left = std::chrono::seconds(30) - (Clock::now() - attacked_at);
    if (left <= Clock::duration::zero())
        return false;
    auto seconds =
        std::chrono::duration_cast<std::chrono::seconds>(left + std::chrono::milliseconds(999)).count();
    send(protocol::system_message(
        "You are allowed to leave if you can keep 30 seconds without being attacked (" +
            std::to_string(seconds) + " to go).",
        1));
    return true;
}
} // namespace vco::game
