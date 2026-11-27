#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/prologue_progress.hpp"
#include "vco/game/sea_world.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
namespace {
bool active(const Json &c) {
    return c.contains("Prologue") && !c["Prologue"].is_null() &&
           c["Prologue"].value("Step", std::string{}) != "Completed" &&
           c["Prologue"].value("Step", std::string{}) != "Skipped";
}
} // namespace
void Player::prologue_state() {
    if (!active(character()))
        return;
    auto &p = character()["Prologue"];
    auto before = p.value("Step", std::string("Captain"));
    auto step = before;
    Items items(data, character());
    if (step == "Provisions" && items.owned("IDName00004590") >= data.prologue["ProvisionCount"].get<int>())
        step = "ReturnToCaptain";
    if (step == "Armament" && p.value("CannonsReceived", false) &&
        character().value("CannonsLeft", 0) + character().value("CannonsRight", 0) >=
            data.prologue["CannonCount"].get<int>() &&
        character()["Ammunition"].is_object() &&
        character()["Ammunition"].value(data.sea_data["DefaultAmmunition"]["Name"].get<std::string>(), 0) >=
            data.prologue["AmmunitionCount"].get<int>()) {
        p["AmmunitionPurchased"] = true;
        step = "Orders";
    }
    if (step == "Orders")
        for (auto &quest : character()["Quests"])
            if (quest["Id"] == data.prologue["LetterQuest"])
                step = "Departure";
    if (step == "Letter")
        for (auto &quest : character()["CompletedQuests"])
            if (quest["Id"] == data.prologue["LetterQuest"])
                step = "Completed";
    p["Step"] = step;
    int hint = prologue_hint(p);
    if (!properties.contains("NoviceTask") || properties["NoviceTask"] != hint)
        set("NoviceTask", hint);
    static const std::map<std::string, int> markers{
        {"Captain", 1000},         {"Ship", 1001},   {"Crew", 1002},      {"Provisions", 1003},
        {"ReturnToCaptain", 1005}, {"Orders", 1006}, {"Departure", 1004}, {"Letter", 24001}};
    int marker = step == "Armament"       ? (p.value("CannonsReceived", false) ? 1008 : 1007)
                 : markers.contains(step) ? markers.at(step)
                                          : 0;
    auto available = marker ? Json::array({Json::array({marker})}) : Json::array();
    if (available != available_tasks) {
        send(data.packets.table_clear("ints"));
        if (!available.empty())
            send(data.packets.table_rows("ints", available));
        available_tasks = available;
    }
    if (step != before) {
        checkpoint();
        show_prologue();
    }
}
bool Player::prologue_talk(int target) {
    if (!active(character()) || target == data.prologue["Recipient"])
        return false;
    prologue_state();
    std::string step = character()["Prologue"]["Step"];
    int page = 0;
    if (target == data.prologue["Captain"]) {
        static const std::map<std::string, int> pages{
            {"Captain", 11},         {"Ship", 23},     {"Crew", 32},  {"Provisions", 34},
            {"ReturnToCaptain", 56}, {"Armament", 58}, {"Orders", 68}};
        page = pages.contains(step) ? pages.at(step) : 82;
    } else if (target == data.prologue["Crew"]) {
        static const std::map<std::string, int> pages{
            {"Captain", 21},         {"Ship", 25},     {"Crew", 36}, {"Provisions", 46},
            {"ReturnToCaptain", 49}, {"Departure", 76}};
        page = pages.contains(step) ? pages.at(step) : 50;
    } else if (target == data.prologue["Shipwright"])
        page = step == "Armament" ? (character()["Prologue"].value("CannonsReceived", false) ? 63 : 59) : 54;
    else
        return false;
    prologue_show(target, page);
    return true;
}
void Player::prologue_show(int target, int page) {
    auto &record = data.prologue_pages.at(std::to_string(page));
    talking = prologue_npc = target;
    prologue_page = page;
    Json entries = Json::array({Json::array({5, 0, std::to_string(page)})});
    int index = 0;
    for (auto &choice : record["Choices"])
        entries.push_back({6, 7000 + index++, choice["Key"]});
    send(protocol::dialogue(target, entries));
}
bool Player::prologue_choose(int target, int option) {
    if (!active(character()) || (target != data.prologue["Captain"] && target != data.prologue["Crew"] &&
                                 target != data.prologue["Shipwright"]))
        return false;
    if (option == 3) {
        close_menu();
        return true;
    }
    if (target != prologue_npc || !prologue_page)
        return true;
    auto page = data.prologue_pages.at(std::to_string(prologue_page));
    int index = option - 7000;
    if (index < 0 || index >= int(page["Choices"].size()))
        return true;
    auto choice = page["Choices"][index];
    std::string effect = choice["Effect"];
    auto &c = character();
    auto &progress = c["Prologue"];
    std::string step = progress["Step"];
    bool captain = target == data.prologue["Captain"], crew = target == data.prologue["Crew"],
         wright = target == data.prologue["Shipwright"];
    bool allowed = true;
    if (effect == "Accept")
        allowed = step == "Captain" && captain;
    else if (effect == "Ship")
        allowed = step == "Ship" && crew && !progress.value("ShipReceived", false);
    else if (effect == "Crew")
        allowed = step == "Crew" && crew && c.value("Sailors", 0) > 0;
    else if (effect == "Funding")
        allowed = step == "ReturnToCaptain" && captain;
    else if (effect == "Cannons")
        allowed = step == "Armament" && wright && !progress.value("CannonsReceived", false);
    else if (effect == "Letter")
        allowed = step == "Orders" && captain;
    else if (effect == "Provisions" || effect == "Hire")
        allowed = crew && progress.value("ShipReceived", false);
    else if (effect == "Trade")
        allowed = wright && progress.value("CannonsReceived", false);
    else if (effect == "Sail")
        allowed = step == "Departure" && crew;
    if (!allowed) {
        close_menu();
        return true;
    }
    prologue_page = 0;
    if (effect == "Close") {
        close_menu();
        return true;
    }
    if (effect == "Skip") {
        skip_prologue();
        return true;
    }
    if (effect == "Accept") {
        c["Money"] = c.value("Money", 0) + data.prologue["FirstSilver"].get<int>();
        set("Money", c["Money"]);
        progress["Step"] = "Ship";
    } else if (effect == "Ship") {
        active_ship();
        progress["ShipReceived"] = true;
        c["Sailors"] = std::min(data.prologue["StartingSailors"].get<int>(), ship_max("Sailors"));
        c["SailorsWounded"] = 0;
        set("NumSailor", c["Sailors"]);
        progress["Step"] = "Crew";
        ship_views();
    } else if (effect == "Crew")
        progress["Step"] = "Provisions";
    else if (effect == "Funding") {
        c["Money"] = c.value("Money", 0) + data.prologue["SecondSilver"].get<int>();
        set("Money", c["Money"]);
        progress["Step"] = "Armament";
    } else if (effect == "Cannons") {
        ensure_ship();
        c["CannonsLeft"] = data.prologue["CannonCount"].get<int>() / 2;
        c["CannonsRight"] = c["CannonsLeft"];
        progress["CannonsReceived"] = true;
        ship_views();
    } else if (effect == "Provisions") {
        for (auto &n : data.npcs)
            if (n["Id"] == target) {
                open_shop(n["Shop"]);
                break;
            }
        prologue_show(target, 46);
        return true;
    } else if (effect == "Trade") {
        open_yard();
        prologue_show(target, 63);
        return true;
    } else if (effect == "Hire") {
        prologue_show(target, 38);
        ask_sailors();
        return true;
    } else if (effect == "Letter") {
        accept_quest(target, data.prologue["LetterQuest"]);
        bool accepted = false;
        for (auto &quest : c["Quests"])
            if (quest["Id"] == data.prologue["LetterQuest"])
                accepted = true;
        if (!accepted)
            return true;
        progress["Step"] = "Departure";
    } else if (effect == "Sail") {
        start_prologue_battle();
        return true;
    }
    prologue_state();
    checkpoint();
    if (progress["Step"] != step)
        show_bbo_tutorial();
    int next = choice.value("Next", 0);
    if (next > 0)
        prologue_show(target, next);
    return true;
}
void Player::skip_prologue() {
    if (!active(character()))
        return;
    auto &quests = character()["Quests"];
    quests.erase(std::remove_if(quests.begin(), quests.end(),
                                [&](auto &q) { return q["Id"] == data.prologue["LetterQuest"]; }),
                 quests.end());
    character()["Prologue"]["Step"] = "Skipped";
    force_land = false;
    travel(data.config["World"]["StartScene"],
           {data.config["World"]["StartX"], data.config["World"]["StartY"], data.config["World"]["StartZ"]});
    quest_state();
}
void Player::start_prologue_battle() {
    auto &c = character();
    auto &progress = c["Prologue"];
    if (progress.is_null() || progress["Step"] != "Departure" || !progress.value("ShipReceived", false) ||
        !progress.value("CannonsReceived", false))
        return;
    bool letter = false;
    for (auto &quest : c["Quests"])
        if (quest["Id"] == data.prologue["LetterQuest"])
            letter = true;
    if (!letter)
        return;
    if (!ready_to_sail() ||
        c.value("CannonsLeft", 0) + c.value("CannonsRight", 0) < data.prologue["CannonCount"].get<int>() ||
        c["Ammunition"].value(data.sea_data["DefaultAmmunition"]["Name"].get<std::string>(), 0) <= 0) {
        prologue_state();
        return;
    }
    progress["Step"] = "Battle";
    force_land = false;
    auto &at = data.prologue["BattleSpawn"];
    travel(data.prologue["BattleScene"], {at[0], at[1], at[2]});
    prologue_state();
}
void Player::travel(int id, Vec3 position) {
    if (transfer_scene && transfer_scene(id, position))
        return;
    prepare_scene_departure();
    enter_scene(id, position);
    checkpoint();
    data.world->arrive(*this);
    if (scene_changed)
        scene_changed(scene);
}
void Player::prepare_scene_departure() {
    data.sea_world->forget(*this);
    sea_sunk = false;
    sea_ready = {};
    data.world->depart(*this);
    combat_target = 0;
    attacked_at = {};
    sea_stance = sea_target = 0;
    arrival.reset();
    cancel_work();
    pending_resource = 0;
    close_menu();
    send(protocol::Writer(4).data);
    route.clear();
    pending_talk = 0;
    clear_scene_interactions();
}
} // namespace vco::game
