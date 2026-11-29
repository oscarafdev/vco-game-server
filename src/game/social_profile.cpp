#include "vco/game/command_arguments.hpp"
#include "vco/game/money_transfer.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
Json Player::social_profile() const {
    auto &record = character();
    std::string title = record.value("Title", std::string{});
    int total = 0, skills = 0;
    for (auto &row : data.skill_rows(record))
        total += row[1].get<int>();
    for (auto &entry : record["Skills"])
        skills += entry.value("Level", 1);
    return {{"Name", record["Name"]},
            {"Title", title},
            {"ChatTitle", title.empty() ? "Lv" + std::to_string(total) : title},
            {"Photo", properties.value("Photo", 0)},
            {"Skills", skills},
            {"Country", properties.value("CountryName", std::string("-"))},
            {"Scene", scene},
            {"Object", object},
            {"Friends", record["Friends"]},
            {"Blacklist", record["Blacklist"]},
            {"EnableTeam", properties.value("EnableTeam", 1)}};
}
bool Player::social_command(const std::vector<std::string> &words) {
    auto &name = words[0];
    if (name == "SendMoney" && words.size() == 3) {
        auto amount = integer_argument(words[2]);
        std::string recipient = words[1];
        if (!amount) {
            amount = integer_argument(words[1]);
            recipient = words[2];
        }
        if (!amount)
            return false;
        transfer_money(*this, recipient, *amount);
        return true;
    }
    if ((name == "AddFriend" || name == "RemoveFriend" || name == "AddBlacklist" ||
         name == "RemoveBlacklist") &&
        (words.size() == 2 || words.size() == 3)) {
        change_friend(words[1], name.starts_with("Add"),
                      name.ends_with("Blacklist") || (words.size() == 3 && words[2] == "1"));
        return true;
    }
    static const std::set<std::string> commands{
        "GetPlayerInfo",       "c1",  "c2", "c4", "c5", "TeamInvite", "TeamObj", "KickOut", "FallOut",
        "ChangeTeamOceanMode", "Team"};
    if (!commands.contains(name))
        return false;
    if (social_action)
        social_action(words);
    else
        send(protocol::system_message(data.text("social.unavailable", "The social service is unavailable.")));
    return true;
}
} // namespace vco::game
