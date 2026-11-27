#include "vco/game/client_control.hpp"
#include "vco/game/command_arguments.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
bool handle_client_control(Player &player, const std::vector<std::string> &words) {
    if (words.empty() || words.front() != "csNetPing" ||
        protocol::client_variant(player.data.config) != protocol::ClientVariant::BountyBay)
        return false;
    const int counter = words.size() > 1 ? integer_argument(words[1]).value_or(0) : 0;
    player.send(protocol::script("scNetPingAck " + std::to_string(counter)));
    return true;
}
} // namespace vco::game
