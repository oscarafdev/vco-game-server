#include "persistence_fixture.hpp"
#include "vco/game/equipment_state.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void repair_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    Player p(data, "repair");
    auto record = data.character_defaults;
    record["Name"] = "CppRepair";
    record["Scene"] = 1024002;
    record["Position"] = {30, 5.09f, -59};
    record["Money"] = 100000;
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    Items items(data, p.character());
    auto &item = items.slots(1)["1"];
    auto instance = item["InstanceId"];
    int maximum = equipment_maximum(data, item);
    check(maximum > 0, "Original starter sword is durable");
    item["WearLoss"] = maximum + 1000;
    int money = p.character()["Money"];
    p.repair_equipment(15, 1, 1);
    check(p.character()["Money"] == money && item["WearLoss"] == maximum + 1000,
          "A repair requires an active merchant or shipyard");
    p.talk(121);
    auto name = item["Name"].get<std::string>();
    auto unrepairable = data.catalog[name].value("Unrepairable", 0);
    data.catalog[name]["Unrepairable"] = 1;
    p.repair_equipment(18, 1, 1);
    check(p.character()["Money"] == money && item["WearLoss"] == maximum + 1000,
          "Catalog irreparability refuses both mutation and debit");
    data.catalog[name]["Unrepairable"] = unrepairable;
    p.repair_equipment(18, 1, 1);
    int cost = maximum * data.ships["Rules"]["RepairPricePerPoint"].get<int>();
    check(p.character()["Money"] == money - cost && item["WearLoss"] == 0 && item["InstanceId"] == instance,
          "Source durability clamps corrupt excess loss and repairs the same physical piece");
    money = p.character()["Money"];
    p.repair_equipment(18, 1, 1);
    check(p.character()["Money"] == money, "A healthy piece cannot be charged twice");
    item["WearLoss"] = 2;
    p.character()["Money"] = 1;
    p.repair_equipment(18, 1, 1);
    check(item["WearLoss"] == 2 && p.character()["Money"] == 1,
          "Insufficient money preserves damage and funds");
    p.character()["Money"] = money;
    p.inventory_command({"Repair", "18", "1", "1"});
    p.checkpoint();
    Player restored(data, "repair-restored");
    restored.document = restart_database(p.document);
    restored.begin();
    auto &repaired = restored.character()["Bags"]["1"]["1"];
    check(repaired["WearLoss"] == 0 && repaired["InstanceId"] == instance &&
              restored.character()["Money"] == money - 4,
          "Repair identity and its single fee survive a SQLite restart");
    std::cout
        << "PASS source equipment repair guards, clamped durability, physical identity and durable debit\n";
}
