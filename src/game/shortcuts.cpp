#include "vco/game/shortcuts.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
std::vector<int> shortcut_keys(const Json &shortcuts) {
    std::vector<int> keys;
    keys.reserve(shortcuts.size());
    for (auto it = shortcuts.begin(); it != shortcuts.end(); ++it)
        keys.push_back(std::stoi(it.key()));
    std::sort(keys.begin(), keys.end());
    return keys;
}
Json shortcut_rows(const Json &shortcuts) {
    Json rows = Json::array();
    for (int key : shortcut_keys(shortcuts)) {
        auto &entry = shortcuts.at(std::to_string(key));
        rows.push_back({key, entry.at("Kind"), entry.at("Name")});
    }
    return rows;
}
void Player::send_shortcuts(bool clear) {
    if (clear)
        send(data.packets.table_clear("Shortcut"));
    auto rows = shortcut_rows(character().at("Shortcuts"));
    if (!rows.empty())
        send(data.packets.table_rows("Shortcut", rows));
}
bool Player::shortcut_command(const std::vector<std::string> &words) {
    auto &name = words[0];
    if (name != "ShortcutPage" && name != "AddShortcut" && name != "RemoveShortcut")
        return false;
    auto integer = [](const std::string &text, int &value) {
        std::size_t end = 0;
        try {
            value = std::stoi(text, &end);
            return end == text.size();
        } catch (const std::exception &) {
            return false;
        }
    };
    int index = 0, kind = 0;
    if (name == "ShortcutPage" && words.size() == 2 && integer(words[1], index)) {
        character()["ShortcutPage"] = index;
        set("ShortcutPage", index);
        dirty = true;
        return true;
    }
    auto &shortcuts = character()["Shortcuts"];
    if (name == "AddShortcut" && words.size() >= 4 && integer(words[1], index) && integer(words[2], kind)) {
        std::string text = words[3];
        for (std::size_t i = 4; i < words.size(); ++i) {
            text += ' ';
            text += words[i];
        }
        shortcuts[std::to_string(index)] = {{"Kind", kind}, {"Name", text}};
    } else if (name == "RemoveShortcut" && words.size() == 2 && integer(words[1], index)) {
        auto keys = shortcut_keys(shortcuts);
        if (index >= 0 && std::size_t(index) < keys.size())
            shortcuts.erase(std::to_string(keys[index]));
    } else
        return false;
    send_shortcuts(true);
    dirty = true;
    return true;
}
} // namespace vco::game
