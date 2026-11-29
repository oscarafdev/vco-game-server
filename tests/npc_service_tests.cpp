#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
void visit(vco::game::Player &player, int id) {
    const auto npc = player.data.npc(id);
    player.enter_scene(npc->at("Scene"), vco::game::Vec3{npc->at("X"), npc->at("Y"), npc->at("Z")});
    player.talk(id);
    player.checkpoint();
}
} // namespace
void npc_service_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    Player player(data, "npc-services");
    auto record = data.character_defaults;
    record["Name"] = "NpcServices";
    record["Money"] = 1000000;
    record["Bank"] = 500;
    record["Reputation"] = 1000000;
    record["Amity"] = 1000;
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    visit(player, 100);
    const auto before = player.character();
    int guild_requests = 0;
    player.guild_action = [&](Json) { ++guild_requests; };
    for (int option : {1, 2, 4, 5, 6, 9, 10, 11, 12, 13, 14, 15, 90, 91, 120, 121, 124, 125,
                       128, 139, 140, 200, 201, 240, 241, 242, 243, 244, 245, 250})
        player.choose_option(100, option);
    player.inventory_command({"DepositMoney", "100"});
    player.inventory_command({"EncashMoney", "100"});
    player.pet_menu(100);
    player.open_warehouse(100);
    player.apply_nobility();
    player.guild_founding = true;
    player.command({"CreateCons", "Unauthorized", "0", "No"});
    player.open_yard();
    player.open_dock();
    player.ship_market();
    player.open_rebuild(100);
    player.open_dye(100);
    player.buy_fleet_supply(0);
    check(player.character() == before && guild_requests == 0 && player.shop.empty() &&
              !player.warehouse_open && !player.fleet_views.dock_open && !player.fleet_views.rebuild_open,
          "A nearby tutor cannot provide bank, warehouse, pet, mail, nobility, guild or shipyard services");
    player.warehouse_open = true; // A stale client window is not authorization.
    player.warehouse_deposit(1, 1, 1);
    player.warehouse_take(1, 1);
    player.expand_warehouse();
    check(player.character() == before, "Stale warehouse window cannot debit or transfer at another NPC");
    player.close_warehouse();
    player.checkpoint();
    Player reconnect(data, "npc-services-reconnect");
    reconnect.document = restart_database(player.document);
    reconnect.begin();
    check(reconnect.character() == before, "Rejected NPC services preserve complete SQLite character state");

    visit(player, 101);
    player.inventory_command({"DepositMoney", "100"});
    check(player.character()["Money"] == 999900 && player.character()["Bank"] == 600,
          "Configured bank accepts original deposit without changing the total balance");
    player.inventory_command({"EncashMoney", "40"});
    check(player.character()["Money"] == 999940 && player.character()["Bank"] == 560,
          "Configured bank accepts the native withdrawal command");
    visit(player, 121);
    player.open_yard();
    player.ship_market();
    player.open_dock();
    player.open_rebuild(121);
    player.open_dye(121);
    const auto at_yard = player.character();
    player.motion = {100, 100, 100, 100, 4};
    player.buy_ship(1, true, "TooFar");
    player.change_ship(1);
    player.rebuild_ship(1);
    player.fleet_dye(true, "0");
    player.buy_fleet_supply(0);
    check(player.character() == at_yard && !player.fleet_views.dock_open && player.shop.empty(),
          "Moving away invalidates naval panels before purchase, switch, rebuild, dye or supply debits");
    visit(player, 101);
    player.close_menu();
    const auto unbound = player.character();
    player.inventory_command({"DepositMoney", "100"});
    player.inventory_command({"EncashMoney", "100"});
    check(player.character() == unbound, "Bank transfers require a current bound interaction");

    visit(player, 141);
    player.inventory_command({"DepositMoney", "100"});
    check(player.character()["Bank"] == unbound["Bank"].get<int>() + 100,
          "Alexandria bank clerk accepts deposits like the Athens bank");
    visit(player, 142);
    player.open_warehouse(142);
    check(player.warehouse_open, "Alexandria warehouse manager opens the warehouse");
    player.close_warehouse();
    visit(player, 160);
    player.open_yard();
    check(player.shop.contains("18"), "Alexandria shipyard boss opens the shipyard");
    player.open_rebuild(160);
    check(player.fleet_views.rebuild_open && player.fleet_views.rebuild.size() == 3,
          "Alexandria is a tier-1 rebuild yard with the three original ship lines");
    bool outskirts_out = false, outskirts_back = false;
    for (auto &link : data.links["Links"]) {
        outskirts_out = outskirts_out || (link["Scene"] == 1032002 && link["TargetScene"] == 1032999);
        outskirts_back = outskirts_back || (link["Scene"] == 1032999 && link["TargetScene"] == 1032002);
    }
    check(outskirts_out && outskirts_back &&
              data.config["ZoneRouting"]["Scenes"].value("1032999", std::string{}) == "zone-east",
          "Alexandria dock and outskirts are linked both ways and served by the Alexandria zone");

    visit(player, 101);
    player.choose_option(101, 293);
    check(player.character().value("Profession", std::string{}).empty(),
          "Only the craft alliance master enrols characters in a profession guild");
    visit(player, 111);
    check(!player.quest_open(13), "Mining profession task is closed to characters without the Miner Guild");
    player.choose_option(111, 282);
    player.choose_option(111, 287);
    check(player.character().value("Profession", std::string{}).empty(),
          "Choosing a guild only shows its offer until the character confirms");
    player.choose_option(111, 293);
    check(player.character()["Profession"] == "Miner" && player.quest_open(13),
          "Joining the Miner Guild opens its profession task");
    player.choose_option(111, 290);
    check(player.character()["Profession"] == "Miner", "A guild member cannot join a second guild");
    player.choose_option(111, 283);
    check(player.character()["Profession"] == "" && !player.quest_open(13),
          "Leaving the guild closes its profession task again");
    std::cout << "PASS configured NPC service authorization, stale panels, native bank transfers, SQLite "
                 "reconnect, Alexandria port services and profession guilds\n";
}
