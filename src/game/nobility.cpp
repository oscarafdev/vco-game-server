#include "vco/game/player.hpp"
namespace vco::game {
namespace {
struct RankCosts {
    std::int64_t reputation, fee;
    int amity;
};
RankCosts rank_costs(const Json &rules, int rank) {
    auto fourth = std::int64_t(rank) * rank * rank * rank;
    return {rules["ReputationFactor"].get<int>() * fourth, rules["FeeFactor"].get<int>() * fourth,
            rules["AmityStep"].get<int>() * rank + rules["AmityBase"].get<int>()};
}
} // namespace
void Player::show_nobility(int npc) {
    if (npc != talking || !require_npc_service("Nobility"))
        return;
    auto &rules = data.rules["Nobility"];
    auto &c = character();
    int rank = c.value("Rank", 0), next = rank + 1;
    auto &titles = rules["Titles"];
    std::string held =
        rank > 0 && rank <= int(titles.size()) ? titles[rank - 1].get<std::string>() : "Commoner";
    Json entries = Json::array();
    std::string text = "You are a ";
    text += held;
    if (next > int(titles.size()))
        text += ". There is no higher title in the realm.";
    else {
        auto costs = rank_costs(rules, next);
        text += " with ";
        text += std::to_string(c.value("Reputation", 0));
        text += " reputation and ";
        text += std::to_string(c.value("Amity", 0));
        text += " amity. The title of ";
        text += titles[next - 1].get<std::string>();
        text += " asks for ";
        text += std::to_string(costs.reputation);
        text += " reputation";
        if (rules["RequireAmity"].get<bool>()) {
            text += ", ";
            text += std::to_string(costs.amity);
            text += " amity";
        }
        text += " and a fee of ";
        text += std::to_string(costs.fee);
        text += " silver coins.";
    }
    entries.push_back({0, 0, text});
    if (next <= int(titles.size()))
        entries.push_back({2, 15, "Apply for the title of " + titles[next - 1].get<std::string>()});
    entries.push_back({2, 3, "Goodbye"});
    send(protocol::dialogue(npc, entries));
}
void Player::apply_nobility() {
    if (!require_npc_service("Nobility"))
        return;
    auto &rules = data.rules["Nobility"];
    auto &c = character();
    int next = c.value("Rank", 0) + 1;
    if (next < 1 || next > int(rules["Titles"].size()))
        return;
    auto costs = rank_costs(rules, next);
    if (c.value("Reputation", 0) < costs.reputation) {
        send(protocol::system_message("Your reputation is too low: " + std::to_string(costs.reputation) +
                                      " is needed."));
        return;
    }
    if (rules["RequireAmity"].get<bool>() && c.value("Amity", 0) < costs.amity) {
        send(protocol::system_message(
            "Your amity with this country is too low: " + std::to_string(costs.amity) + " is needed."));
        return;
    }
    if (c.value("Money", 0) < costs.fee) {
        send(protocol::system_message("The application costs " + std::to_string(costs.fee) +
                                      " silver coins."));
        return;
    }
    c["Money"] = c.value("Money", 0) - costs.fee;
    c["Rank"] = next;
    set("Money", c["Money"]);
    set("Rank", next);
    grant_title(rules["Titles"][next - 1]);
    dirty = true;
}
void Player::grant_title(const std::string &title) {
    auto &titles = character()["Titles"];
    if (std::find(titles.begin(), titles.end(), title) != titles.end())
        return;
    titles.push_back(title);
    dirty = true;
    Json rows = Json::array();
    for (auto &entry : titles)
        rows.push_back({entry});
    send(data.packets.table_clear("TitleList"));
    send(data.packets.table_rows("TitleList", rows));
    send(protocol::system_message("You have earned the title " + title + ".", 3));
}
} // namespace vco::game
