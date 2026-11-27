#include "vco/game/quest_tracking.hpp"
#include "vco/game/client_diagnostics.hpp"
#include "vco/game/player.hpp"
#include <charconv>
#include <limits>

namespace vco::game {
namespace {
bool bbo(const Player &player) {
    return protocol::client_variant(player.data.config) == protocol::ClientVariant::BountyBay;
}
std::optional<int> identifier(const Json &value) {
    if (!value.is_number_integer())
        return {};
    if (value.is_number_unsigned()) {
        const auto number = value.get<std::uint64_t>();
        if (number == 0 || number > std::uint64_t(std::numeric_limits<int>::max()))
            return {};
        return static_cast<int>(number);
    }
    const auto number = value.get<std::int64_t>();
    if (number <= 0 || number > std::numeric_limits<int>::max())
        return {};
    return static_cast<int>(number);
}
std::optional<int> argument(const std::vector<std::string> &words) {
    // UILogic_Main.dll formats the buttons as cs[Un]AttachTask %d.
    if (words.size() != 2)
        return {};
    int id = 0;
    const auto &text = words.back();
    const auto parsed = std::from_chars(text.data(), text.data() + text.size(), id);
    if (parsed.ec != std::errc{} || parsed.ptr != text.data() + text.size() || id <= 0)
        return {};
    return id;
}
class QuestTracking {
    Json &character_;
    bool accepted(int id) const;

  public:
    explicit QuestTracking(Json &character) : character_(character) {}
    bool reconcile();
    bool attach(int id);
    bool detach(int id);
    Json rows() const;
};
bool QuestTracking::accepted(int id) const {
    if (!character_.contains("Quests") || !character_.at("Quests").is_array())
        return false;
    return std::any_of(
        character_.at("Quests").begin(), character_.at("Quests").end(), [&](const Json &quest) {
            return quest.is_object() && quest.contains("Id") && identifier(quest.at("Id")) == id;
        });
}
bool QuestTracking::reconcile() {
    Json next = Json::array();
    const auto found = character_.find("TrackedQuests");
    if (found != character_.end() && found->is_array())
        for (const auto &value : *found) {
            const auto id = identifier(value);
            if (id && accepted(*id) && std::find(next.begin(), next.end(), *id) == next.end())
                next.push_back(*id);
        }
    if (found != character_.end() && *found == next)
        return false;
    character_["TrackedQuests"] = std::move(next);
    return true;
}
bool QuestTracking::attach(int id) {
    auto &tracked = character_.at("TrackedQuests");
    if (id <= 0 || !accepted(id) || std::find(tracked.begin(), tracked.end(), id) != tracked.end())
        return false;
    tracked.push_back(id);
    return true;
}
bool QuestTracking::detach(int id) {
    auto &tracked = character_.at("TrackedQuests");
    const auto found = std::find(tracked.begin(), tracked.end(), id);
    if (found == tracked.end())
        return false;
    tracked.erase(found);
    return true;
}
Json QuestTracking::rows() const {
    Json rows = Json::array();
    for (const auto &id : character_.at("TrackedQuests"))
        rows.push_back(Json::array({id}));
    return rows;
}
} // namespace
void send_quest_tracking(Player &player) {
    if (!bbo(player))
        return;
    QuestTracking tracking(player.character());
    player.dirty |= tracking.reconcile();
    for (auto &packet : player.tracked_journal.replace(player.data.packets, tracking.rows()))
        player.send(std::move(packet));
}
bool handle_quest_tracking_command(Player &player, const std::vector<std::string> &words) {
    if (words.empty() ||
        (words[0] != "csAttachTask" && words[0] != "csUnAttachTask" && words[0] != "csAutoAttachTask") ||
        !bbo(player))
        return false;
    if (words[0] == "csAutoAttachTask") {
        report_client_gap(player, "command", words[0],
                          words.size() == 1 ? "unimplemented" : "invalid_arguments");
        return true;
    }
    const auto id = argument(words);
    if (!id) {
        report_client_gap(player, "command", words[0], "invalid_arguments");
        return true;
    }
    QuestTracking tracking(player.character());
    player.dirty |= tracking.reconcile();
    const bool changed = words[0] == "csAttachTask" ? tracking.attach(*id) : tracking.detach(*id);
    player.dirty |= changed;
    send_quest_tracking(player);
    return true;
}
} // namespace vco::game
