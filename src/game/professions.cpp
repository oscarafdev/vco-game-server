#include "vco/game/player.hpp"
// Profession guilds of the beta client (NpcMenuStr.ini NpcTxt00000330-357): the craft
// alliance master enrols a character in one guild, whose profession quests then open.
namespace vco::game {
namespace {
constexpr int menu_option = 280, about_option = 281, apply_option = 282, leave_option = 283,
              choose_first = 284, join_first = 290, guild_slots = 6;
} // namespace
const Json *Player::profession_guild(const std::string &key) const {
    for (auto &guild : data.rules["Professions"])
        if (guild["Key"] == key)
            return &guild;
    return nullptr;
}
std::string Player::profession_name(const Json &guild) const {
    return data.text("profession." + guild["Key"].get<std::string>() + ".name", guild["Name"].get<std::string>());
}
void Player::profession_menu(int target) {
    auto current = character().value("Profession", std::string{});
    Json entries = Json::array();
    if (auto guild = profession_guild(current))
        entries.push_back({0, 0, data.text("profession.member", "You belong to the {0}.", {profession_name(*guild)})});
    else
        entries.push_back({0, 0, data.text("profession.menu", "What can I do for you?")});
    entries.push_back({2, about_option, data.text("profession.whatIs", "What is the Guild?")});
    if (current.empty())
        entries.push_back({2, apply_option, data.text("profession.apply", "Apply to join")});
    else
        entries.push_back({2, leave_option, data.text("profession.leave", "Leave the guild")});
    entries.push_back({2, 3, data.text("npc.option.Bye", "Goodbye")});
    send(protocol::dialogue(target, entries));
}
bool Player::profession_option(int target, int option) {
    if (option < menu_option || option >= join_first + guild_slots)
        return false;
    if (!require_npc_service("Profession"))
        return true;
    auto &guilds = data.rules["Professions"];
    auto back = Json::array({2, menu_option, data.text("profession.back", "Back")});
    auto &c = character();
    auto current = c.value("Profession", std::string{});
    if (option == menu_option) {
        profession_menu(target);
    } else if (option == about_option) {
        send(protocol::dialogue(
            target, Json::array({Json::array({0, 0,
                                              data.text("profession.about",
                                                        "Guild means that the people with the same occupation "
                                                        "gather together. You can accept occupation tasks after "
                                                        "joining it. Once you have accomplished the task, you will "
                                                        "receive extra reward and experiences.")}),
                                 back})));
    } else if (option == apply_option || option >= choose_first) {
        if (!current.empty()) {
            send(protocol::dialogue(
                target, Json::array({Json::array({0, 0, data.text("profession.already", "You are already a member.")}),
                                     back})));
            return true;
        }
        if (option == apply_option) {
            Json entries = Json::array({Json::array({0, 0, data.text("profession.choose", "Which Guild do you want to join?")})});
            for (int i = 0; i < int(guilds.size()) && i < guild_slots; ++i)
                entries.push_back({2, choose_first + i, profession_name(guilds[i])});
            entries.push_back(back);
            send(protocol::dialogue(target, entries));
            return true;
        }
        bool joining = option >= join_first;
        int index = option - (joining ? join_first : choose_first);
        if (index < 0 || index >= int(guilds.size()))
            return true;
        auto &guild = guilds[index];
        auto key = guild["Key"].get<std::string>();
        if (!joining) {
            send(protocol::dialogue(
                target, Json::array({Json::array({0, 0, data.text("profession." + key + ".offer", guild["Offer"].get<std::string>())}),
                                     Json::array({2, join_first + index, data.text("profession.confirm", "Yes")}),
                                     Json::array({2, apply_option, data.text("profession.back", "Back")})})));
            return true;
        }
        c["Profession"] = key;
        dirty = true;
        auto welcome = data.text("profession." + key + ".welcome", guild["Welcome"].get<std::string>());
        send(protocol::system_message(welcome));
        send(protocol::dialogue(target, Json::array({Json::array({0, 0, welcome}), back})));
    } else if (option == leave_option) {
        if (!current.empty()) {
            c["Profession"] = "";
            dirty = true;
            send(protocol::system_message(data.text("profession.left", "You've left the guild!")));
        }
        profession_menu(target);
    }
    return true;
}
} // namespace vco::game
