#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void voyage_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto record = data.character_defaults;
    record["Name"] = "CppProvisions";
    record["Money"] = 200;
    record["Scene"] = 1024002;
    record["Position"] = {-17, 3.51f, -40};
    record["Items"] = {{"1", {{"Name", "IDName00004590"}, {"Amount", 5}, {"Cost", 0}}},
                       {"2", {{"Name", "KEEP"}, {"Amount", 3}}}};
    record["Bags"] = {{"8", {{"1", {{"Name", "IDName00004590"}, {"Amount", 7}, {"Cost", 0}}}}}};
    Player player(data, "provisions");
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    Items items(data, player.character());
    check(items.owned("IDName00004590") == 12 && player.character()["Items"].size() == 1,
          "Legacy supplies move to hold once");
    player.talking = 120;
    for (auto &npc : data.npcs)
        if (npc["Id"] == 120)
            player.open_shop(npc["Shop"]);
    bool purchased = false;
    for (auto it = player.shop.begin(); it != player.shop.end() && !purchased; ++it)
        for (auto row = it.value().begin(); row != it.value().end(); ++row)
            if (row.value()["Name"] == "IDName00004590") {
                player.buy(std::stoi(it.key()), std::stoi(row.key()), 10);
                purchased = true;
                break;
            }
    check(purchased && player.character()["Money"] == 180 && items.owned("IDName00004590") == 22 &&
              player.properties["SupplySum"] == 22,
          "Paid Docker purchase immediately updates actual hold supplies");
    check(items.slots(8).size() == 1 && items.slots(8)["1"]["Cost"] == 0,
          "Weighted cost merges gifted and purchased provisions in one hold slot");
    if (std::getenv("VCO_RESOURCE_PATH")) {
        player.sail_off();
        check(player.sea && player.scene == 1024003,
              "Actual purchased hold provisions satisfy original departure to coastal waters");
    } else
        player.sea = true;
    for (int i = 0; i < data.sea_data["Rules"]["SupplyDaySeconds"].get<int>(); ++i) {
        player.last_second -= std::chrono::seconds(2);
        player.tick_second();
    }
    check(items.owned("IDName00004590") == 21 && player.properties["SupplySum"] == 21,
          "One original supply interval consumes actual cargo once");
    player.skill_level("SKILL_NAVIGATE", 1);
    player.character()["SkillExperience"]["SKILL_NAVIGATE"] = 0;
    player.motion.move_to(player.motion.x + 1000, player.motion.z);
    for (int i = 0; i < 10; ++i) {
        player.last_second -= std::chrono::seconds(2);
        player.tick_second();
    }
    check(data.skill(player.character(), "SKILL_NAVIGATE") == 2 &&
              player.character()["SkillExperience"]["SKILL_NAVIGATE"] == 100 &&
              player.active_ship()["ExpMove"] == 5,
          "Moving voyage awards original navigation and maneuver experience");
    player.gain_ship("Move", 395);
    check(player.active_ship()["LevelMove"] == 2 && player.active_ship()["ExpMove"] == 0,
          "Ship attribute level consumes the original 400 experience threshold");
    player.gain_ship("Move", 1000000000);
    check(player.active_ship()["LevelMove"] == 11 && player.active_ship()["ExpMove"] == 0,
          "Starter ship attributes stop at the original tier cap");
    player.checkpoint();
    auto saved = restart_database(player.document);
    Player restored(data, "provisions-restored");
    restored.document = saved;
    restored.begin();
    check(Items(data, restored.character()).owned("IDName00004590") == 21 &&
              restored.character()["Items"]["2"]["Amount"] == 3 &&
              restored.active_ship()["LevelMove"] == 11 && restored.character()["Money"] == 180,
          "Cargo consumption and ship progression survive reconnect without repeated migration");
    // Synthetic stock changes exercise the reference foreign-market pricing branch only.
    restored.skill_level("SKILL_SPEECHCRAFT", 6);
    restored.shop = {{"21", {{"1", {{"Name", "IDName00003419"}, {"Cost", 23}, {"Photo", 170108}}}}}};
    check(restored.sale_price("IDName00003419") == 13,
          "A stocked trade good sells at the original hometown price");
    restored.shop["21"]["1"]["Name"] = "IDName00003428";
    check(restored.sale_price("IDName00003419") == 27,
          "Foreign-market eloquence bonus and tax retain original integer rounding");
    Items cargo(data, restored.character());
    auto bananas = restored.product("IDName00003419", 10);
    bananas["Cost"] = 26;
    check(cargo.give(bananas, 8, true), "First purchased trade lot fits");
    bananas["Cost"] = 23;
    check(cargo.give(bananas, 8, true), "Second trade lot merges");
    bool averaged = false;
    for (auto &item : cargo.slots(8))
        if (item["Name"] == "IDName00003419")
            averaged = item["Amount"] == 20 && item["Cost"] == 24;
    check(averaged, "Different purchase prices preserve the weighted acquisition cost in one cargo slot");
    std::cout << "PASS provision purchase/display/consumption/reconnect, voyage and ship experience, "
                 "weighted cargo costs and trade pricing\n";
}
