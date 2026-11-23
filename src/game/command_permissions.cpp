#include "vco/game/command_permissions.hpp"
#include "vco/protocol/packets.hpp"
#include <array>
namespace vco::game {
CommandPermissions::CommandPermissions(const Json &settings) {
    const auto policy = settings.value("CommandPermissions", Json::object());
    if (!policy.is_object())
        throw std::invalid_argument("CommandPermissions must be an object");
    development_mode_ = policy.value("DevelopmentMode", false);
    const auto accounts = policy.value("Administrators", Json::array());
    if (!accounts.is_array())
        throw std::invalid_argument("CommandPermissions.Administrators must be an array");
    for (const auto &account : accounts) {
        const auto name = protocol::normalize_identity(account.get<std::string>());
        if (name.empty())
            throw std::invalid_argument("Administrator must be a valid beta account name");
        administrators_.insert("login:" + name);
    }
}
bool CommandPermissions::privileged(std::string_view command) {
    constexpr std::array<std::string_view, 9> commands{"/go",  "/ship", "/tp",   "/money", "/points",
                                                       "/rep", "/exp",  "/heal", "/script"};
    return std::find(commands.begin(), commands.end(), command) != commands.end();
}
bool CommandPermissions::allows(const std::string &account) const {
    return development_mode_ || administrators_.contains(account);
}
} // namespace vco::game
