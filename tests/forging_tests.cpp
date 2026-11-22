#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "work_fixture.hpp"
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void forging_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "ForgeFixture";
    record["Scene"] = 1024999;
    record["Position"] = {289.2f, 3.4f, -113};
    record["RulesVersion"] = 1;
    record["Items"] = Json::object();
    record["Bags"] = Json::object();
    record["LearnedSkills"] = {{"SKILL_LUMBER", 1}, {"SKILL_FOUNDRY", 1}};
    record["Prologue"] = {{"Step", "Completed"}};
    Player player(data, "forge");
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    Items inventory(data, player.character());
    const Json *node = nullptr;
    for (auto &candidate : data.resources["Nodes"])
        if (candidate["Id"] == "athens-level-one-log")
            node = &candidate;
    check(node, "Original logging fixture exists");
    player.motion = {(*node)["X"], (*node)["Z"], (*node)["X"], (*node)["Z"], 4};
    player.harvest(*node);
    player.tick_work();
    check(!player.work && inventory.owned("IDName00004602") == 0, "Logging requires the original axe");
    check(inventory.give(player.product((*node)["Tool"], 1), 3), "Logging tool fits");
    player.harvest(*node);
    finish_work(player);
    check(inventory.owned("IDName00004602") == 3, "Logging yields exactly the original three logs");
    player.craft("IDName00003846");
    finish_work(player);
    check(inventory.owned("IDName00004602") == 0 && inventory.owned("IDName00003846") == 1,
          "Three original logs process into one timber");
    player.craft("IDName00000346");
    check(!player.work && inventory.owned("IDName00003846") == 1 && inventory.slots(1).empty(),
          "Missing iron cannot consume timber or create equipment");
    check(inventory.give(player.product("IDName00003823", 1), 8), "Metal can be supplied from cargo");
    for (int slot = 1; slot <= 18; ++slot)
        inventory.slots(1)[std::to_string(slot)] = player.product("IDName00000342", 1);
    player.craft("IDName00000346");
    check(!player.work && inventory.owned("IDName00003846") == 1 && inventory.owned("IDName00003823") == 1,
          "Full equipment bag refuses forging without consuming either ingredient");
    inventory.slots(1) = Json::object();
    player.craft("IDName00000346");
    check(player.work.has_value(), "Valid forging starts");
    player.cancel_work();
    player.tick_work();
    check(inventory.owned("IDName00003846") == 1 && inventory.owned("IDName00003823") == 1,
          "Cancelled forging preserves bag and hold ingredients");
    player.craft("IDName00000346");
    finish_work(player);
    player.tick_work();
    check(inventory.owned("IDName00003846") == 0 && inventory.owned("IDName00003823") == 0 &&
              inventory.owned_in(3, "IDName00000346") == 0 && inventory.slots(1).size() == 1,
          "Completed forging consumes both locations and delivers one physical equipment item");
    auto identity = inventory.slots(1)["1"]["InstanceId"];
    int attack = player.properties["AT"];
    player.inventory_command({"Select", "1", "2", "1"});
    check(inventory.slots(4)["1"]["Name"] == "IDName00000346" &&
              inventory.slots(4)["1"]["InstanceId"] == identity &&
              player.properties["AT"].get<int>() > attack && player.properties["RightHand"] == 4000040,
          "Forged sword can equip and updates original combat stats and visible model");
    Player reconnect(data, "forge-reconnect");
    reconnect.document = restart_database(player.document);
    reconnect.begin();
    Items restored(data, reconnect.character());
    check(restored.owned("IDName00003846") == 0 && restored.owned("IDName00003823") == 0 &&
              restored.slots(4)["1"]["InstanceId"] == identity &&
              reconnect.properties["RightHand"] == 4000040,
          "Real database reconnect preserves equipped sword identity/model and consumed materials");
    std::cout << "PASS original forging: logging tool, timber processing, missing input, full equipment bag, "
                 "cancellation, cargo ingredients, equip stats/model and reconnect\n";
}
