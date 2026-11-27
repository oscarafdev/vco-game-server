#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/quest_rules.hpp"
#include "vco/game/quest_tracking.hpp"
#include "vco/game/bbo_profession_quests.hpp"
#include "vco/game/client_diagnostics.hpp"
#include <ctime>
#include <set>
namespace vco::game {
namespace {
const Json *quest(const Data &data, int id) {
    for (auto &q : data.quests)
        if (q["Id"] == id)
            return &q;
    return nullptr;
}
std::string today() {
    auto time = std::time(nullptr);
    std::tm local{};
#ifdef _WIN32
    localtime_s(&local, &time);
#else
    localtime_r(&time, &local);
#endif
    return std::to_string(local.tm_year + 1900) + "-" + std::to_string(local.tm_mon + 1) + "-" +
           std::to_string(local.tm_mday);
}
bool prologue_active(const Json &c) {
    return c.contains("Prologue") && !c["Prologue"].is_null() && c["Prologue"]["Step"] != "Completed" &&
           c["Prologue"]["Step"] != "Skipped";
}
} // namespace
bool Player::quest_open(int id) const {
    auto q = quest(data, id);
    if (!q)
        return false;
    auto &c = character();
    if (id == data.prologue["LetterQuest"] && (c["Prologue"].is_null() || c["Prologue"]["Step"] != "Orders"))
        return false;
    std::set<int> completed;
    for (auto &done : c["CompletedQuests"]) {
        int key = done["Id"];
        completed.insert(key);
        if (key == id)
            return false;
    }
    for (auto &progress : c["Quests"])
        if (progress["Id"] == id)
            return false;
    return quest_unlocked(*q, completed);
}
void Player::quest_state() {
    refresh_bbo_profession_objectives(*this);
    auto &c = character();
    Items inventory(data, c);
    Json accepted = Json::array(), objectives = Json::array(), completed = Json::array();
    int row = 0;
    for (auto &progress : c["Quests"]) {
        const auto state = bbo_accepted_quest_state(data, progress);
        if (!state) {
            report_client_gap(*this, "state", "BboQuest", "invalid_saved_quest_group");
            continue;
        }
        int id = progress["Id"];
        auto q = bbo_native_quest(data, progress) ? nullptr : quest(data, id);
        if (q && (*q)["Kind"] == "Bring") {
            int amount = std::min((*q)["Count"].get<int>(), inventory.owned((*q)["Item"]));
            int old = progress.value("Count", 0);
            if (old != amount) {
                progress["Count"] = amount;
                send(protocol::script("UpdateTaskState " + std::to_string(row) + " " +
                                      std::to_string(amount)));
                dirty = true;
                if (old < (*q)["Count"].get<int>() && amount >= (*q)["Count"].get<int>())
                    send(protocol::system_message(
                        data.text("quest.ready", "{0}: done. Return for your reward.",
                                  {data.text("quest." + std::to_string(id) + ".name", (*q)["Name"])}),
                        1));
            }
        }
        accepted.push_back({id, *state, progress.value("Date", std::string{})});
        if (q && (*q)["Kind"] != "Talk") {
            objectives.push_back({id, quest_record_type(*q), 0, 0, (*q)["Count"], progress.value("Count", 0),
                                  0, (*q)["TargetName"]});
            ++row;
        }
    }
    for (auto &progress : c["CompletedQuests"])
        completed.push_back({progress["Id"], progress.value("Date", std::string{})});
    for (auto &packet : accepted_journal.replace(data.packets, accepted))
        send(std::move(packet));
    for (auto &packet : objective_journal.replace(data.packets, objectives))
        send(std::move(packet));
    for (auto &packet : completed_journal.replace(data.packets, completed))
        send(std::move(packet));
    if (!prologue_active(c)) {
        Json available = Json::array();
        for (auto &q : data.quests)
            if (quest_open(q["Id"]))
                available.push_back({q["Id"]});
        if (available != available_tasks) {
            send(data.packets.table_clear("ints"));
            if (!available.empty())
                send(data.packets.table_rows("ints", available));
            available_tasks = available;
        }
    }
    if (!properties.contains("SeeRw_ListNum"))
        set("SeeRw_ListNum", 0);
    if (!properties.contains("SeeMemoryNum"))
        set("SeeMemoryNum", 0);
    send_quest_tracking(*this);
}
void Player::show_quests(int npc) {
    if (talking != npc || !service_range())
        return;
    quest_state();
    Json entries = Json::array();
    for (std::size_t i = 0; i < data.quests.size(); ++i) {
        auto &q = data.quests[i];
        if (q["Giver"] == npc && quest_open(q["Id"]))
            entries.push_back(
                {2, 100 + i, data.text("quest." + std::to_string(q["Id"].get<int>()) + ".name", q["Name"])});
    }
    auto text =
        data.text(entries.empty() ? "quest.noWork" : "quest.workAvailable",
                  entries.empty() ? "I have no work for you right now." : "I could use a capable hand.");
    entries.insert(entries.begin(), Json::array({0, 0, text}));
    entries.push_back({2, 3, data.text("npc.option.Bye", "Goodbye")});
    send(protocol::dialogue(npc, entries));
}
void Player::accept_quest(int npc, int id) {
    if (trading() || stall.open)
        return;
    auto q = quest(data, id);
    if (!q || (*q)["Giver"] != npc || talking != npc || !service_range() || !quest_open(id)) {
        send(protocol::system_message(data.text("quest.unavailable", "That task is not available.")));
        return;
    }
    auto &c = character();
    c["Quests"].push_back({{"Id", id}, {"Count", 0}, {"Date", today()}});
    dirty = true;
    quest_state();
    auto label = data.text("quest." + std::to_string(id) + ".name", (*q)["Name"]);
    send(protocol::system_message(data.text("quest.accepted", "Task accepted: {0}.", {label}), 1));
    send(protocol::dialogue(
        npc,
        Json::array({Json::array({0, 0, data.text("quest." + std::to_string(id) + ".offer", (*q)["Offer"])}),
                     Json::array({2, 3, data.text("npc.option.Bye", "Goodbye")})})));
    tutorial_quest_changed();
}
void Player::talk_quests(int npc) {
    if (trading() || stall.open)
        return;
    if (talking != npc || !service_range())
        return;
    quest_state();
    std::vector<int> ready;
    auto &c = character();
    for (auto &progress : c["Quests"]) {
        // Tagged BBO missions require their complete original contract; they
        // must never reach beta rewards through a colliding numeric identifier.
        if (bbo_native_quest(data, progress))
            continue;
        auto q = quest(data, progress["Id"]);
        if (!q || quest_return_to(*q) != npc)
            continue;
        if ((*q)["Id"] == data.prologue["LetterQuest"] &&
            (c["Prologue"].is_null() || c["Prologue"]["Step"] != "Letter"))
            continue;
        if ((*q)["Kind"] != "Talk" && progress.value("Count", 0) < (*q)["Count"].get<int>())
            continue;
        ready.push_back((*q)["Id"]);
    }
    for (int id : ready) {
        auto q = quest(data, id);
        if (!q)
            continue;
        Json rewards = Json::array(), consumed = Json::array();
        for (auto &item : (*q)["RewardItems"])
            rewards.push_back(product(item["Key"], item["Count"]));
        if ((*q)["Kind"] == "Bring")
            consumed.push_back({{"Name", (*q)["Item"]}, {"Amount", (*q)["Count"]}});
        if (!can_receive(rewards, consumed)) {
            send(protocol::system_message(data.text("quest.noRewardCapacity",
                                                    "Free space and carrying capacity for all rewards, then "
                                                    "speak to me again. Your task and items are kept.")));
            continue;
        }
        auto before = c;
        Items inventory(data, c);
        for (auto &item : consumed)
            inventory.take_owned(item["Name"], item["Amount"]);
        auto &accepted = c["Quests"];
        accepted.erase(
            std::remove_if(accepted.begin(), accepted.end(), [&](auto &p) { return p["Id"] == id; }),
            accepted.end());
        c["CompletedQuests"].push_back({{"Id", id}, {"Count", (*q)["Count"]}, {"Date", today()}});
        receive_products(rewards);
        sync_inventory(before);
        c["Money"] = std::min<std::int64_t>(data.rules["Economy"]["SilverCap"].get<std::int64_t>(),
                                            std::int64_t(c.value("Money", 0)) + (*q)["Gold"].get<int>());
        c["Amity"] = c.value("Amity", 0) + (*q)["Amity"].get<int>();
        c["Reputation"] = std::min<std::int64_t>(2147483647, std::int64_t(c.value("Reputation", 0)) +
                                                                 (*q)["Reputation"].get<int>());
        set("Money", c["Money"]);
        set("Credit", c["Reputation"]);
        if (properties.value("SeeRw_ListNum", 0) == -id)
            set("SeeRw_ListNum", 0);
        send(protocol::system_message(data.text("quest." + std::to_string(id) + ".done", (*q)["Done"])));
        send(protocol::system_message(
            data.text("quest.completed", "Task completed: {0}. You receive {1} silver coins.",
                      {data.text("quest." + std::to_string(id) + ".name", (*q)["Name"]),
                       std::to_string((*q)["Gold"].get<int>())}),
            3));
        if ((*q)["Experience"].get<int>() > 0 && !(*q)["Skill"].get<std::string>().empty())
            gain_skill((*q)["Skill"], (*q)["Experience"]);
        dirty = true;
        quest_state();
        tutorial_quest_changed();
    }
}
void Player::count_kill(int id, const std::string &name) {
    tutorial_monster_killed(id, name);
    if (id != 0)
        gain_pet_experience(10);
    auto lower = [](std::string s) {
        for (auto &c : s)
            c = std::tolower(static_cast<unsigned char>(c));
        return s;
    };
    int row = 0;
    for (auto &progress : character()["Quests"]) {
        if (bbo_native_quest(data, progress))
            continue;
        auto q = quest(data, progress["Id"]);
        if (!q || (*q)["Kind"] == "Talk")
            continue;
        if ((*q)["Kind"] == "Kill" && progress.value("Count", 0) < (*q)["Count"].get<int>()) {
            auto wanted = (*q)["TargetName"].get<std::string>();
            for (auto &monster : data.monsters)
                if (monster["Id"] == (*q)["Target"]) {
                    wanted = monster["Name"];
                    break;
                }
            if ((id != 0 && (*q)["Target"] == id) || (!name.empty() && lower(name) == lower(wanted))) {
                progress["Count"] = progress.value("Count", 0) + 1;
                send(protocol::script("UpdateTaskState " + std::to_string(row) + " " +
                                      std::to_string(progress["Count"].get<int>())));
                dirty = true;
            }
        }
        ++row;
    }
    quest_state();
}
} // namespace vco::game
