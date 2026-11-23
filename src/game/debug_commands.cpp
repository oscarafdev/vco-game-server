#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
bool Player::debug_command(const std::vector<std::string> &words) {
    auto &name = words[0];
    if (CommandPermissions::privileged(name) && !data.command_permissions.allows(account)) {
        send(protocol::system_message(
            data.text("command.permissionDenied", "This command requires administrator permission.")));
        return true;
    }
    if ((name == "/go" || name == "/ship") && words.size() == 2) {
        int destination = std::stoi(words[1]);
        if (!data.scene(destination).exists) {
            send(protocol::system_message("no such scene " + std::to_string(destination)));
            return true;
        }
        force_land = name == "/go";
        auto position =
            data.navigation(destination) ? data.navigation(destination)->spawn().value_or(Vec3{}) : Vec3{};
        if (destination == data.config["World"]["StartScene"])
            position = {data.config["World"]["StartX"], data.config["World"]["StartY"],
                        data.config["World"]["StartZ"]};
        travel(destination, position);
        return true;
    }
    if (name == "/tp" && words.size() == 3) {
        float x = std::stof(words[1]), z = std::stof(words[2]);
        if (!std::isfinite(x) || !std::isfinite(z))
            return true;
        arrival.reset();
        route.clear();
        cancel_interaction();
        close_menu();
        int heading = motion.heading_now();
        tutorial_origin = naval_tutorial_origin = Point{x, z};
        motion = {x, z, x, z, motion.speed, heading, motion.turn};
        send(protocol::place(1, x, height, z, x, z, 0, heading));
        data.world->emit(scene, protocol::place(object, x, height, z, x, z, 0, heading), this);
        checkpoint();
        return true;
    }
    if ((name == "/money" || name == "/points" || name == "/rep") && words.size() == 2) {
        int value = std::stoi(words[1]);
        if (value < 0)
            return true;
        if (name == "/money") {
            character()["Money"] = std::min(value, data.rules["Economy"]["SilverCap"].get<int>());
            set("Money", character()["Money"]);
        } else if (name == "/points") {
            character()["GamePoints"] = value;
            send(protocol::system_message("Remaining Point: " + std::to_string(value)));
        } else if (value > 0) {
            character()["Reputation"] =
                std::min<std::int64_t>(2147483647, std::int64_t(character().value("Reputation", 0)) + value);
            set("Credit", character()["Reputation"]);
            send(protocol::system_message("Your reputation rises by " + std::to_string(value) + "."));
        }
        dirty = true;
        return true;
    }
    if (name == "/exp" && words.size() == 3) {
        gain_skill(words[1], std::stoi(words[2]));
        return true;
    }
    if (name == "/where") {
        auto at = motion.now();
        std::ostringstream line;
        line.imbue(std::locale::classic());
        line.setf(std::ios::fixed);
        line.precision(1);
        line << "scene " << scene << " at " << at.x << ", " << at.z;
        send(protocol::system_message(line.str()));
        return true;
    }
    if (name == "/heal") {
        set("HP", properties["MaxHP"]);
        set("RatioHP", 100);
        return true;
    }
    if (name == "/script" && words.size() >= 2) {
        std::string script;
        for (std::size_t i = 1; i < words.size(); ++i) {
            if (i > 1)
                script += ' ';
            script += words[i];
        }
        std::string decoded;
        for (std::size_t i = 0; i < script.size(); ++i)
            if (script[i] == '\\' && i + 1 < script.size() && script[i + 1] == 'n') {
                decoded += '\n';
                ++i;
            } else
                decoded += script[i];
        send(protocol::script(decoded, 1));
        return true;
    }
    return false;
}
} // namespace vco::game
