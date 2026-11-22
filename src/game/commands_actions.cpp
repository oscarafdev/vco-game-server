#include "vco/game/player.hpp"
#include <cmath>
namespace vco::game {
int Data::gesture(const std::string &name) const {
    int code = action(name, -1);
    if (code >= 0)
        return code;
    auto suffix = name.find_last_of('_');
    auto animation = name + "0";
    if (suffix != std::string::npos && suffix > 0 && suffix + 1 < name.size() &&
        std::all_of(name.begin() + suffix + 1, name.end(), [](unsigned char c) { return std::isdigit(c); }))
        animation = name.substr(0, suffix) + "0" + name.substr(suffix);
    for (auto it = gestures.begin(); it != gestures.end(); ++it) {
        auto candidate = it.key(), lower = animation;
        for (auto &c : candidate)
            c = std::tolower(static_cast<unsigned char>(c));
        for (auto &c : lower)
            c = std::tolower(static_cast<unsigned char>(c));
        if (candidate == lower)
            return action(it.value(), -1);
    }
    return -1;
}
bool Player::action_command(const std::vector<std::string> &words) {
    const auto &name = words[0];
    if (name == "DoAction" && words.size() == 2) {
        int index = data.action(words[1], -1);
        if (index >= 0)
            play_action(index);
        return true;
    }
    if (name == "AskSit" && words.size() == 1) {
        if (sea || properties.value("HP", 0) <= 0)
            return true;
        bool next = !sitting;
        int index = data.gesture(next ? "sitting" : "standing");
        if (index >= 0) {
            cancel_interaction();
            close_menu();
            play_action(index);
            sitting = next;
        }
        return true;
    }
    if (name == "3DWALK" || name == "3DRUN") {
        walking = name == "3DWALK";
        set("IsRun", walking ? 0 : 1);
        if (!sea) {
            auto destination =
                route.empty() ? Point{motion.destination_x, motion.destination_z} : route.back();
            move_to({destination});
        }
        return true;
    }
    if (name == "3DST" && words.size() == 3) {
        int previous_scene = scene;
        tick_travel();
        if (scene == previous_scene)
            stop();
        return true;
    }
    if (name == "3DCS")
        return true;
    if (name == "AdjShipSpeed" && words.size() == 2) {
        std::size_t end = 0;
        float value = std::stof(words[1], &end);
        if (end == words[1].size() && std::isfinite(value))
            set_sail(value);
        return true;
    }
    if (name == "AutoDrive") {
        set("AutoDrive", words.size() > 1 && words[1] == "1" ? 1 : 0);
        return true;
    }
    if (name == "GoHome") {
        if (!scene_locked()) {
            force_land = false;
            int home = data.config["World"]["StartScene"];
            travel(home, {data.config["World"]["StartX"], data.config["World"]["StartY"],
                          data.config["World"]["StartZ"]});
        }
        return true;
    }
    if (name == "SetTitle") {
        std::string title;
        for (std::size_t i = 1; i < words.size(); ++i) {
            if (i > 1)
                title += ' ';
            title += words[i];
        }
        title = protocol::truncate_latin1(title, 30);
        character()["Title"] = title;
        set("Title", title);
        dirty = true;
        return true;
    }
    return false;
}
} // namespace vco::game
