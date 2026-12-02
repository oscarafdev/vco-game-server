#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void Player::change_friend(std::string name, bool add, bool blacklist) {
    auto &names = character()[blacklist ? "Blacklist" : "Friends"];
    std::string list = blacklist ? "blacklist" : "friend list";
    if (add) {
        if (auto other = data.world->by_name(name))
            name = other->character()["Name"];
        if (protocol::equal_text(name, character()["Name"])) {
            send(protocol::system_message(data.text("friends.cannotAddSelf", "You cannot add yourself.")));
            return;
        }
        if (std::any_of(names.begin(), names.end(), [&](auto &entry) {
                return protocol::equal_text(entry.template get<std::string>(), name);
            })) {
            send(protocol::system_message(name + " is already on your " + list + "."));
            return;
        }
        if (names.size() >= data.social_rules["FriendLimit"].get<std::size_t>()) {
            send(protocol::system_message("Your " + list + " is full."));
            return;
        }
        names.push_back(name);
        std::sort(names.begin(), names.end(),
                  [](const Json &a, const Json &b) { return a.get<std::string>() < b.get<std::string>(); });
        send(protocol::system_message(name + " was added to your " + list + "."));
    } else {
        auto found = std::find_if(names.begin(), names.end(), [&](auto &entry) {
            return protocol::equal_text(entry.template get<std::string>(), name);
        });
        if (found == names.end())
            return;
        name = found->get<std::string>();
        names.erase(found);
        send(protocol::system_message(name + " was removed from your " + list + "."));
    }
    dirty = true;
}
} // namespace vco::game
