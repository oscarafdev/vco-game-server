#include "vco/game/native_dialogue_resources.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
namespace vco::game {
namespace {
const Json *npc(Data &data, int id) {
    for (auto &entry : data.npcs)
        if (entry["Id"] == id)
            return &entry;
    return nullptr;
}
int action(const std::string &key) {
    static const std::map<std::string, int> codes{{"Trade", 1},
                                                  {"Bank", 2},
                                                  {"Bye", 3},
                                                  {"Sail", 4},
                                                  {"Deposit", 5},
                                                  {"Withdraw", 6},
                                                  {"SkillTutor", 7},
                                                  {"Quests", 8},
                                                  {"Pet", 9},
                                                  {"Mail", 10},
                                                  {"Collect", 11},
                                                  {"Warehouse", 12},
                                                  {"WarehouseExpand", 13},
                                                  {"Nobility", 14},
                                                  {"NobilityApply", 15},
                                                  {"Guild", 200}};
    return codes.contains(key) ? codes.at(key) : 0;
}
float squared(Point a, Point b) {
    return (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z);
}
} // namespace
void Player::close_menu() {
    if (!talking)
        return;
    close_warehouse();
    close_fleet_views();
    talking = 0;
    prologue_page = prologue_npc = 0;
    send(protocol::script("CloseMenu"));
    for (auto it = shop.begin(); it != shop.end(); ++it)
        send(protocol::Writer(0x1d).u8(std::stoi(it.key())).data);
    shop.clear();
}
bool Player::service_range() {
    auto definition = npc(data, talking);
    if (definition && !sea && (*definition)["Scene"] == scene) {
        auto at = motion.now();
        float radius = data.rules["Combat"].value("NpcReach", 3.f);
        if (squared({at.x, at.z}, {(*definition)["X"], (*definition)["Z"]}) <= radius * radius)
            return true;
    }
    close_menu();
    send(protocol::system_message(
        data.text("interaction.tooFar", "Move closer to the character to use their services.")));
    return false;
}
void Player::interact(int target) {
    selected_player = 0;
    if (click_pet(target))
        return;
    if (sea_click(target))
        return;
    if (click_link(target))
        return;
    if (data.world->definition(target)) {
        start_attack(target);
        return;
    }
    for (auto &node : data.resources["Nodes"])
        if (node["ObjectId"] == target && node["Scene"] == scene) {
            if (work && work->kind == "harvest" && work->key == node["Id"])
                return;
            cancel_work();
            pending_talk = 0;
            close_menu();
            pending_resource = target;
            approach_resource();
            return;
        }
    if (auto player = data.world->by_object(target);
        player && player.get() != this && player->scene == scene) {
        selected_player = target;
        if (player->stall.open)
            open_booth(player);
        return;
    }
    auto definition = npc(data, target);
    if (!definition || sea || properties.value("HP", 0) <= 0 || (*definition)["Scene"] != scene)
        return;
    cancel_interaction();
    close_menu();
    pending_talk = target;
    tick_interaction();
}
void Player::tick_interaction() {
    if (combat_target) {
        tick_combat();
        return;
    }
    if (pending_resource) {
        approach_resource();
        return;
    }
    if (!pending_talk)
        return;
    auto definition = npc(data, pending_talk);
    if (!definition || sea || properties.value("HP", 0) <= 0 || (*definition)["Scene"] != scene) {
        pending_talk = 0;
        return;
    }
    auto at = motion.now();
    Point target{(*definition)["X"], (*definition)["Z"]};
    float reach = data.rules["Combat"].value("NpcReach", 3.f);
    if (squared({at.x, at.z}, target) > reach * reach) {
        Point destination = route.empty() ? Point{motion.destination_x, motion.destination_z} : route.back();
        if (squared(destination, target) <= reach * reach * .9f * .9f)
            return;
        auto nav = data.navigation(scene);
        auto path = nav ? nav->to_range({at.x, at.z}, target, height, reach * .85f) : std::nullopt;
        if (!path) {
            pending_talk = 0;
            stop();
            return;
        }
        route.assign(path->begin(), path->end());
        next_segment();
        return;
    }
    int id = pending_talk;
    pending_talk = 0;
    stop();
    talk(id);
}
void Player::talk(int target) {
    talking = target;
    if (!service_range())
        return;
    tutorial_npc_talked(target);
    talk_quests(target);
    if (prologue_talk(target))
        return;
    auto definition = npc(data, target);
    if (!definition)
        return;
    auto &n = *definition;
    if (!n["Shop"].is_null() && n["Shop"].contains("18")) {
        shipyard_menu(target);
        return;
    }
    Json entries = Json::array();
    auto resource = n.value("GreetingResourceKey", std::string{});
    if (!resource.empty())
        entries.push_back(native_dialogue_text(resource));
    else
        entries.push_back({0, 0,
                           data.text("npc." + std::to_string(target) + ".greeting",
                                     n.value("Greeting", std::string("Good day.")))});
    if (target == data.tutorial_rules["DockerId"] && !character()["Tutorial"].is_null())
        entries.push_back({2, data.tutorial_rules["TutorialOption"],
                           data.text("tutorial.menu", "Read the captain's guide")});
    if (target == data.tutorial_rules["DockerId"] && missing_voyage_provisions() > 0)
        entries.push_back({2, data.tutorial_rules["ProvisionsOption"], voyage_provisions_offer()});
    if (n["Options"].empty())
        entries.push_back({2, 3, data.text("npc.option.Bye", "Goodbye")});
    for (auto &choice : n["Options"]) {
        auto key = choice["Action"].get<std::string>();
        auto text = choice.value("ResourceKey", std::string{});
        if (!text.empty())
            entries.push_back(native_dialogue_option(action(key), text));
        else
            entries.push_back(
                {2, action(key), data.text("npc.option." + key, choice.value("Text", std::string{}))});
    }
    send(protocol::dialogue(target, entries));
}
void Player::choose_option(int target, int option) {
    if (target != talking || !service_range())
        return;
    if (prologue_choose(target, option))
        return;
    if (option == data.tutorial_rules["TutorialOption"]) {
        tutorial_dialogue(target);
        return;
    }
    if (option == data.tutorial_rules["ProvisionsOption"]) {
        buy_voyage_provisions(target);
        return;
    }
    if (shipyard_option(target, option))
        return;
    if (fleet_option(target, option))
        return;
    if (option >= 200 && option <= 239) {
        guild_option(target, option);
        return;
    }
    if (option >= 100 && option < 100 + int(data.quests.size())) {
        accept_quest(target, data.quests[option - 100]["Id"]);
        return;
    }
    auto definition = npc(data, target);
    if (!definition)
        return;
    switch (option) {
    case 4:
        sail_off();
        return;
    case 8:
        show_quests(target);
        return;
    case 3:
        close_menu();
        return;
    case 1:
        if ((*definition).contains("Shop") && !(*definition)["Shop"].is_null()) {
            open_shop((*definition)["Shop"]);
            send(protocol::dialogue(
                target,
                Json::array(
                    {Json::array({0, 0, "Click an item to buy it. Press Sell, then click one of yours."}),
                     Json::array({2, 3, "Goodbye"})})));
        }
        return;
    case 2:
        send(protocol::dialogue(
            target, Json::array({Json::array({0, 0,
                                              "You have " + std::to_string(character().value("Bank", 0)) +
                                                  " gold in the bank and carry " +
                                                  std::to_string(character().value("Money", 0)) + "."}),
                                 Json::array({2, 5, "Deposit 100"}), Json::array({2, 6, "Withdraw 100"}),
                                 Json::array({2, 3, "Goodbye"})})));
        return;
    case 5:
        inventory_command({"DepositMoney", "100"});
        choose_option(target, 2);
        return;
    case 6:
        inventory_command({"EncashMoney", "100"});
        choose_option(target, 2);
        return;
    case 7:
        open_tutor();
        return;
    case 9:
        pet_menu(target);
        return;
    case 10:
        send(protocol::script("OpenSendItem"));
        return;
    case 11:
        receive_mail();
        return;
    case 90:
        toggle_pet();
        pet_menu(target);
        return;
    case 91:
        open_pet_window();
        return;
    case 12:
        open_warehouse(target);
        return;
    case 13:
        expand_warehouse();
        open_warehouse(target);
        return;
    case 14:
        show_nobility(target);
        return;
    case 15:
        apply_nobility();
        show_nobility(target);
        return;
    default:
        log("zone", "Pending NPC service " + std::to_string(option));
        return;
    }
}
} // namespace vco::game
