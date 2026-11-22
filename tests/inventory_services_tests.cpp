#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/warehouse.hpp"
#include <set>
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void inventory_services_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    const Json *manager = nullptr;
    for (auto &npc : data.npcs)
        for (auto &option : npc["Options"])
            if (option["Action"] == "Warehouse") {
                manager = &npc;
                break;
            }
    check(manager, "Original warehouse manager exists");
    auto record = data.character_defaults;
    record["Name"] = "CppInventory";
    record["Money"] = 20000;
    record["Scene"] = (*manager)["Scene"];
    record["Position"] = {(*manager)["X"], (*manager)["Y"], (*manager)["Z"]};
    Player p(data, "inventory-services");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    auto &c = p.character();
    Items items(data, c);
    auto physical = items.slots(1)["1"]["InstanceId"];
    auto owned = c;
    check(p.pick_to_hand(1, 1), "Selecting original equipment creates a cursor representation");
    check(c == owned, "Picking a cursor never removes or changes ownership");
    p.place_held("a");
    check(items.slots(4)["1"]["InstanceId"] == physical && p.cursor.item.is_null(),
          "Native HandTo a equips the original piece and empties its cursor");
    p.inventory_command({"Unlay", "1"});
    p.command({"TakeUp", "3", "1", "2"});
    check(p.cursor.item["Amount"] == 2 && items.slots(3)["1"]["Amount"] == 5,
          "Partial cursor retains the complete owned potion stack");
    p.command({"UseToBoxItem", "3", "1", "1", "1"});
    check(items.slots(3)["1"]["Amount"] == 5 && p.cursor.item.is_null(),
          "Unverified item combinations are explicitly refused without consuming anything");
    p.exchange_target = 999;
    p.command({"UseTo", "3", "1"});
    check(items.slots(3)["1"]["Amount"] == 5,
          "Directed potion use cannot consume against another player target");
    p.exchange_target = 0;
    p.set("HP", 1);
    p.command({"UseTo", "3", "1"});
    check(items.slots(3)["1"]["Amount"] == 4 && p.heal_pool > 0,
          "Self-directed original potion consumes exactly once and starts its real healing pool");
    p.pick_to_hand(3, 1);
    p.command({"HandToShortcut", "7"});
    check(c["Shortcuts"]["7"]["Kind"] == 3 && c["Shortcuts"]["7"]["Name"] == items.slots(3)["1"]["Name"] &&
              p.cursor.item.is_null(),
          "Native held-item shortcut stores an item reference without moving ownership");
    p.talk((*manager)["Id"]);
    p.open_warehouse((*manager)["Id"]);
    check(p.warehouse_open, "Original NPC service opens a bound warehouse view");
    items.slots(1)["1"]["WearLoss"] = 9;
    p.inventory_command({"Select", "1", "0", "1"});
    check(!items.slots(1).contains("1") && c["Warehouse"]["1"]["InstanceId"] == physical &&
              c["Warehouse"]["1"]["WearLoss"] == 9,
          "Warehouse stores the same physical damaged piece");
    p.command({"TakeUp", "26", "1", "1"});
    check(items.slots(1)["1"]["InstanceId"] == physical && items.slots(1)["1"]["WearLoss"] == 9 &&
              c["Warehouse"].empty(),
          "Warehouse withdrawal restores the same identity and damage to its original equipment bag");
    std::string material = "IDName00004658";
    int unit = data.catalog[material].value("Weight", 0);
    check(unit > 0, "Original pincer has a real warehouse weight");
    Warehouse warehouse(data, c);
    int fits = int(warehouse.maximum() / unit), amount = fits + 20;
    check(items.give(p.product(material, amount), 3), "Weighted material fixture fits an owned stack");
    int material_slot = 0;
    for (auto item = items.slots(3).begin(); item != items.slots(3).end(); ++item)
        if (item.value()["Name"] == material)
            material_slot = std::stoi(item.key());
    p.warehouse_deposit(3, material_slot, amount);
    check(warehouse.load() <= warehouse.maximum() &&
              items.slots(3)[std::to_string(material_slot)]["Amount"] == 20,
          "Warehouse stores only the original available load and preserves the remainder");
    int money = c["Money"], lot = data.rules["Economy"]["WarehouseLoadLot"],
        price = data.rules["Economy"]["WarehouseLoadPrice"];
    double previous_max = warehouse.maximum();
    p.expand_warehouse();
    check(c["Money"] == money - lot * price && warehouse.maximum() == previous_max + lot,
          "Warehouse expansion charges its configured load lot exactly");
    auto before = c["Warehouse"];
    p.motion = {1000, 1000, 1000, 1000, 4};
    p.warehouse_take(1, 1);
    check(!p.warehouse_open && c["Warehouse"] == before,
          "Moving outside the original NPC reach invalidates the warehouse without a remote withdrawal");
    p.checkpoint();
    Player restored(data, "inventory-restored");
    restored.document = restart_database(p.document);
    restored.begin();
    check(restored.character()["Warehouse"] == c["Warehouse"] &&
              restored.character()["WarehouseLoad"] == c["WarehouseLoad"] &&
              restored.character()["Shortcuts"]["7"] == c["Shortcuts"]["7"],
          "Stored inventory, paid capacity and held-item shortcuts survive a SQLite restart");
    auto legacy = record;
    legacy["Name"] = "CppOverflow";
    legacy["Items"] = Json::object();
    legacy["Bags"] = {{"1", Json::object()}, {"4", Json::object()}};
    std::set<std::string> identities;
    for (int slot = 1; slot <= 20; ++slot) {
        legacy["Items"][std::to_string(slot)] = p.product(material, 1);
        auto identity = uuid();
        identities.insert(identity);
        legacy["Bags"]["1"][std::to_string(slot)] = {{"Name", "IDName00000342"},
                                                     {"Photo", 210001},
                                                     {"Amount", 1},
                                                     {"InstanceId", identity},
                                                     {"WearLoss", slot}};
    }
    auto extra = uuid();
    identities.insert(extra);
    legacy["Bags"]["4"]["9"] = {
        {"Name", "IDName00000342"}, {"Photo", 210001}, {"Amount", 1}, {"InstanceId", extra}, {"WearLoss", 3}};
    Player overflow(data, "overflow");
    overflow.document = {{"Characters", Json::array({legacy})}};
    overflow.begin();
    auto &fixed = overflow.character();
    std::set<std::string> actual;
    int total = 0;
    auto observe = [&](const Json &bag) {
        for (auto &item : bag) {
            if (item.contains("InstanceId"))
                actual.insert(item["InstanceId"].get<std::string>());
            if (item["Name"] == material)
                total += item.value("Amount", 1);
        }
    };
    observe(fixed["Items"]);
    for (auto &bag : fixed["Bags"])
        observe(bag);
    observe(fixed["Warehouse"]);
    check(actual == identities && total == 20 && fixed["Items"].size() == 18 &&
              fixed["Bags"]["1"].size() == 18 && fixed["Bags"]["4"].size() == 1,
          "Legacy overflow conserves every material and physical identity in valid bags or the warehouse");
    std::cout << "PASS native cursor ownership/directed-use/shortcuts, bound warehouse "
                 "weight/capacity/identity, legacy overflow and durable reconnect\n";
}
