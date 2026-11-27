#include "vco/game/player.hpp"
#include <cmath>
#include <sstream>
namespace vco::game {
void Player::state_tables() {
    auto &c = character();
    if (protocol::client_variant(data.config) == protocol::ClientVariant::BountyBay)
        send(data.packets.table_clear("Task_Attached"));
    skill_state();
    send_shortcuts(false);
    for (auto name :
         {"Friends", "Blacklist", "Team", "Task_Accepted", "Task_Completed", "Task_Record", "ints"})
        send(data.packets.table_rows(name, Json::array()));
    Json titles = Json::array();
    for (auto &title : c["Titles"])
        titles.push_back({title});
    send(data.packets.table_rows("TitleList", titles));
    prologue_state();
    quest_state();
    mail_state();
    Json making = Json::array();
    for (auto &recipe : data.recipes)
        making.push_back({recipe["Name"], recipe["Category"]});
    if (!making.empty())
        send(data.packets.table_rows("MakingItem", making));
    if (data.scene(scene).ocean) {
        Json rows = Json::array();
        for (int row = 0; row < 128; ++row) {
            Json words = Json::array();
            for (int column = 0; column < 2; ++column) {
                int index = row * 2 + column;
                words.push_back(c.contains("VisitedOcean") && index < int(c["VisitedOcean"].size())
                                    ? c["VisitedOcean"][index]
                                    : Json(0));
            }
            rows.push_back(words);
        }
        send(data.packets.table_rows("VisitedOcean", rows));
    }
}
} // namespace vco::game
