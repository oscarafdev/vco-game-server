#include "directory_fixture.hpp"
#include "game_fixture.hpp"
#include "vco/game/equipment_state.hpp"
#include "vco/game/items.hpp"
#include "vco/game/world.hpp"
#include <set>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void equipment_regression_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    Json piece = {{"Name", "IDName00000346"}, {"Photo", 210002}, {"Amount", 1}};
    auto parcel = data.mail_rules["Parcel"];
    parcel["Item"] = piece;
    parcel["View"] = 1;
    auto record = data.character_defaults;
    record["Name"] = "EquipmentFixture";
    record["RulesVersion"] = 1;
    record["Money"] = 1000;
    record["Scene"] = 1024002;
    record["Position"] = {30, 5.09f, -59};
    record["Items"] = Json::object();
    record["Bags"] = {{"1", {{"1", piece}}}, {"4", {{"1", piece}}}};
    record["Warehouse"] = {{"1", piece}};
    record["Parcels"] = Json::array({parcel});
    record["Wear"] = {{"IDName00000346", 19}};
    record["LearnedSkills"] = {{"SKILL_SWORD", 1}};
    record["Prologue"] = {{"Step", "Completed"}};
    auto p = std::make_shared<Player>(data, "equipment-owner");
    p->account = "equipment-owner";
    p->object = 4001;
    p->document = {{"Characters", Json::array({record})}};
    p->begin();
    data.world->join(p);
    auto &c = p->character();
    std::set<std::string> ids;
    for (auto item : std::vector<Json>{c["Bags"]["1"]["1"], c["Bags"]["4"]["1"], c["Warehouse"]["1"],
                                       c["Parcels"][0]["Item"]}) {
        check(
            item["WearLoss"] == 19 && equipment_durability(data, item) == 81,
            "Legacy wear migrates independently to bag, worn, warehouse and pending parcel without healing");
        ids.insert(item["InstanceId"]);
    }
    check(ids.size() == 4 && c["Wear"].is_null() && !data.initialize(c),
          "Repeated migration preserves four unique physical IDs and cleared legacy wear");
    Items items(data, c);
    check(items.give(piece, 1), "Fresh duplicate can be received");
    auto fresh = items.slots(1)["2"];
    check(fresh["WearLoss"] == 0 && equipment_durability(data, fresh) == 100 &&
              !ids.contains(fresh["InstanceId"]),
          "New copy of previously damaged type starts undamaged with its own ID");
    check(data.item_properties(items.slots(4)["1"], 1)["DFG"] == 81,
          "Native durability properties represent the selected physical piece");
    items.take(1, 2, 1);
    data.ships["Rules"]["WearChance"] = 1.0;
    p->wear_equipment();
    check(items.slots(4)["1"]["WearLoss"] == 20 && items.slots(1)["1"]["WearLoss"] == 19,
          "Combat wears only actual equipped duplicate");
    auto worn = items.slots(4)["1"]["InstanceId"], spare = items.slots(1)["1"]["InstanceId"];
    p->inventory_command({"Select", "1", "2", "1"});
    check(items.slots(4)["1"]["InstanceId"] == spare && items.slots(4)["1"]["WearLoss"] == 19 &&
              items.slots(1)["1"]["InstanceId"] == worn && items.slots(1)["1"]["WearLoss"] == 20,
          "Identical weapon swap retains both independent IDs and wear");
    p->talk(121);
    p->repair_equipment(18, 1, 1);
    int expected = 1000 - 20 * data.ships["Rules"]["RepairPricePerPoint"].get<int>();
    check(items.slots(1)["1"]["WearLoss"] == 0 && items.slots(4)["1"]["WearLoss"] == 19 &&
              c["Money"] == expected,
          "Repair debits only selected duplicate and leaves other wear unchanged");
    p->repair_equipment(18, 1, 1);
    check(c["Money"] == expected, "Healthy piece cannot incur another repair fee");
    p->close_menu();
    const Json *manager = nullptr;
    for (auto &npc : data.npcs)
        for (auto &option : npc["Options"])
            if (option["Action"] == "Warehouse")
                manager = &npc;
    check(manager, "Original warehouse service exists");
    p->travel(manager->at("Scene"), {manager->at("X"), manager->at("Y"), manager->at("Z")});
    p->talk(manager->at("Id"));
    p->open_warehouse(manager->at("Id"));
    check(p->warehouse_select(1, 0, 1), "Original warehouse selection deposits equipment");
    int depot = 0;
    for (auto it = c["Warehouse"].begin(); it != c["Warehouse"].end(); ++it)
        if (it.value()["InstanceId"] == worn)
            depot = std::stoi(it.key());
    check(depot > 0, "Stored repaired physical piece is present");
    p->warehouse_take(depot, 1);
    check(items.slots(1)["1"]["InstanceId"] == worn && items.slots(1)["1"]["WearLoss"] == 0,
          "Warehouse withdrawal preserves original repaired identity");
    p->close_menu();
    auto peer_record = data.character_defaults;
    peer_record["Name"] = "EquipmentRecipient";
    peer_record["RulesVersion"] = 1;
    peer_record["Items"] = Json::object();
    peer_record["Bags"] = Json::object();
    peer_record["Scene"] = p->scene;
    peer_record["Prologue"] = {{"Step", "Completed"}};
    auto peer = std::make_shared<Player>(data, "equipment-recipient");
    peer->account = "equipment-recipient";
    peer->object = 4002;
    peer->document = {{"Characters", Json::array({peer_record})}};
    peer->begin();
    data.world->join(peer);
    ActorStorageFixture storage;
    storage.attach(p);
    storage.attach(peer);
    auto directory = fixture_directory(data, storage);
    p->resolve_characters = [directory](auto names, auto complete) {
        directory->resolve(std::move(names), std::move(complete));
    };
    p->send_parcel(1, 1, 1, "EquipmentRecipient", "equipment state QA");
    storage.tick();
    storage.acknowledge();
    check(peer->character()["Parcels"].size() == 1 &&
              peer->character()["Parcels"][0]["Item"]["InstanceId"] == worn,
          "Atomic mail carries original repaired piece to its real owner");
    peer->take_parcel(1, 2);
    peer->take_parcel(1, 2);
    check(peer->character()["Parcels"].empty() && peer->character()["Warehouse"].size() == 1 &&
              peer->character()["Warehouse"]["1"]["InstanceId"] == worn &&
              peer->character()["Warehouse"]["1"]["WearLoss"] == 0,
          "Parcel collection into recipient warehouse preserves state and cannot repeat");
    Player reload(data, "equipment-reload");
    reload.document = restart_database(p->document);
    reload.begin();
    check(reload.character()["Bags"]["4"]["1"]["InstanceId"] == spare &&
              reload.character()["Bags"]["4"]["1"]["WearLoss"] == 19 &&
              reload.character()["Bags"]["1"].empty() &&
              reload.character()["Parcels"][0]["Item"]["WearLoss"] == 19,
          "Reconnect preserves damaged duplicate and old pending parcel without resurrecting mailed gear");
    auto receiver = restart_database(peer->document);
    check(receiver["Characters"][0]["Warehouse"]["1"]["InstanceId"] == worn,
          "Recipient database persistence retains original physical ID");
    reload.character()["Bags"]["4"]["1"]["WearLoss"] = 100;
    reload.refresh_stats();
    int broken = reload.properties["AT"];
    reload.travel(1024002, {30, 5.09f, -59});
    reload.talk(121);
    reload.repair_equipment(18, 4, 1);
    check(reload.properties["AT"] == broken + 4,
          "Repairing broken equipped original sword immediately restores its four attack contribution");
    directory->shutdown();
    check(directory->idle(), "Equipment mail leaves no offline ownership");
    data.world->leave(p->session);
    data.world->leave(peer->session);
    std::cout << "PASS original equipment migration, individual IDs/wear, fresh copies, native durability, "
                 "duplicate swap, selected repair, warehouse, atomic mail and durable reconnect\n";
}
