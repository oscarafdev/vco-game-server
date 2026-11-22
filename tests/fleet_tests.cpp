#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void fleet_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    Player p(data, "fleet");
    auto record = data.character_defaults;
    record["Name"] = "CppFleet";
    record["Scene"] = 1024002;
    record["Position"] = {30, 5.09f, -59};
    record["Money"] = 10000;
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.talk(121);
    auto &c = p.character();
    Items items(data, c);
    check(p.talking == 121, "Original shipwright opens a bound service interaction");
    p.ship_hull(100);
    p.ship_sail(50);
    int money = c["Money"];
    p.repair_ship();
    check(c["ShipHull"] == p.ship_max("Hull") && c["ShipSail"] == p.ship_max("Sail") && c["Money"] == money,
          "Original starter-tier repair restores both hull and sails for its configured free fee");
    p.sailors(4, 2);
    p.change_sailors(100);
    check(c["Sailors"] == 28 && c["SailorsWounded"] == 2 && c["Money"] == money,
          "Free initial crew respects healthy plus wounded capacity");
    p.heal_sailors();
    p.change_sailors(5, true);
    check(c["Sailors"] == 25 && c["SailorsWounded"] == 0,
          "Healing and dismissal operate on their original separate crew counts");
    p.ship_hull(100);
    p.ship_sail(50);
    p.open_yard();
    p.ship_market();
    check(p.fleet_views.market.size() ==
              std::count_if(data.ships["Ships"].begin(), data.ships["Ships"].end(),
                            [](const Json &type) { return type["Sold"].get<bool>(); }),
          "Only ships marked sold in the original catalog are offered");
    int price = p.fleet_views.market[0]["Price"];
    p.buy_ship(1, true, "Bergantin");
    check(c["Fleet"].size() == 2 && c["ActiveShip"] == 1 && c["ShipName"] == "Bergantin" &&
              c["Money"] == money - price && c["CannonsLeft"] == 0 && c["CannonsRight"] == 0,
          "Buying a flagship charges its source price and does not copy another ship's cannons");
    p.open_dock();
    p.change_ship(2);
    check(c["ActiveShip"] == 0 && c["ShipHull"] == 100 && c["ShipSail"] == 50 && c["CannonsLeft"] == 2,
          "Dock switch restores the selected ship's individual damage and equipment");
    p.change_ship(1);
    check(c["ActiveShip"] == 1 && c["ShipName"] == "Bergantin" && c["ShipHull"] == p.ship_max("Hull") &&
              c["CannonsLeft"] == 0,
          "Switching back preserves the new hull without inheriting the old hull's condition");
    p.change_ship(2);
    p.skill_level("SKILL_NAVIGATE", 1);
    p.open_rebuild(121);
    check(p.fleet_views.rebuild.size() == 3, "Source first refit offers its three original ship kinds");
    check(items.give(p.product("IDName00003846", 2), 3) && items.give(p.product("IDName00003823", 2), 8),
          "Refit material fixture fits");
    money = c["Money"];
    p.rebuild_ship(1);
    check(p.ship_type()["Tier"] == 0 && c["Money"] == money && items.owned("IDName00003846") == 2,
          "Refit requires original personal-bag materials and cannot silently consume hold stock");
    check(items.take_in(8, "IDName00003823", 2) && items.give(p.product("IDName00003823", 2), 3),
          "Move refit iron into original bag");
    p.rebuild_ship(1);
    check(p.ship_type()["Tier"] == 1 && c["Money"] == money - 500 && items.owned("IDName00003846") == 0 &&
              items.owned("IDName00003823") == 0 && c["ShipHull"] == p.ship_max("Hull") &&
              c["ShipSail"] == p.ship_max("Sail"),
          "Original refit consumes two wood and iron, charges500 and upgrades its real hull model");
    money = c["Money"];
    p.rebuild_ship(1);
    check(c["Money"] == money && !p.fleet_views.rebuild_open, "Consumed refit offers cannot be replayed");
    p.ship_hull(p.ship_max("Hull") - 10);
    p.ship_sail(p.ship_max("Sail") - 5);
    p.repair_ship();
    check(c["Money"] == money - 30,
          "Nonstarter repair charges the source two-silver fee for actual hull and sail damage");
    p.sailors(10, 2);
    money = c["Money"];
    p.heal_sailors();
    p.change_sailors(1);
    check(c["Sailors"] == 13 && c["SailorsWounded"] == 0 && c["Money"] == money - 40,
          "Paid healing costs half the original sailor price and hire costs the full price");
    p.open_dye(121);
    int supply_index = -1;
    for (std::size_t i = 0; i < data.ships["Supplies"].size(); ++i)
        if (data.ships["Supplies"][i]["Item"] == "IDName00000918")
            supply_index = i;
    check(supply_index >= 0, "Original paint supply exists");
    p.buy_fleet_supply(supply_index);
    money = c["Money"];
    p.fleet_dye(false, "1");
    check(p.active_ship()["Color"] == 1 && items.owned_in(3, "IDName00000918") == 0 &&
              c["Money"] == money - 300,
          "Hull paint uses its source item and fee on a dyeable real ship model");
    money = c["Money"];
    p.fleet_dye(false, "1");
    check(c["Money"] == money, "Reapplying current paint does not consume another item or fee");
    p.rename_ship("ÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁ");
    check(c["ShipName"] == "ÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁÁ" && c["Money"] == money - 50,
          "Ship name length counts original Latin1 characters instead of UTF8 bytes");
    p.checkpoint();
    Player restored(data, "fleet-reconnect");
    restored.document = restart_database(p.document);
    restored.begin();
    check(restored.ship_type()["Tier"] == 1 && restored.active_ship()["Color"] == 1 &&
              restored.character()["ShipName"] == c["ShipName"] &&
              restored.character()["Money"] == c["Money"] && restored.character()["Fleet"].size() == 2,
          "Bought fleet, refit, paint and name survive a real database restart");
    p.motion = {1000, 1000, 1000, 1000, 4};
    p.talking = 121;
    p.ship_hull(1);
    money = c["Money"];
    p.repair_ship();
    check(c["ShipHull"] == 1 && c["Money"] == money && p.talking == 0 && !p.fleet_views.dock_open,
          "Remote repair is refused and invalidates NPC-bound offers");
    std::cout << "PASS source shipyard fees/crew/range, fleet purchase/switch, refit ingredients, paint, "
                 "Latin1 names and durable reconnect\n";
}
