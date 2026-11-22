#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void gameplay_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto record = data.character_defaults;
    record["Name"] = "CppGameplay";
    record["Money"] = 1000;
    record["Scene"] = 1024002;
    record["Position"] = {45.4f, 5.09f, -16.2f};
    Player player(data, "fixture");
    player.account = "login:fixture";
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    check(data.skill(player.character(), "SKILL_SWORD") == 1, "Starter sword skill must be available");
    auto sword = player.character()["Bags"]["1"]["1"];
    auto id = sword["InstanceId"];
    check(player.inventory_command({"Select", "1", "2", "1"}), "Native gear command");
    check(player.character()["Bags"]["4"]["1"]["InstanceId"] == id && player.properties["AT"].get<int>() > 2,
          "Equipping preserves identity and updates attack");
    int armed = player.properties["AT"];
    auto &worn = player.character()["Bags"]["4"]["1"];
    auto name = worn["Name"].get<std::string>();
    worn["WearLoss"] = data.catalog[name]["DFGMax"];
    player.refresh_stats();
    check(player.properties["AT"].get<int>() < armed && player.properties["FightSkill"] == "SKILL_SWORD",
          "Broken equipment loses bonuses while retaining its original combat skill");
    player.character()["Bags"]["4"]["1"]["WearLoss"] = 0;
    player.refresh_stats();
    auto before = player.character()["Items"];
    player.use_item(1);
    check(player.character()["Items"] == before, "Full-health potion use must not consume an item");
    player.properties["HP"] = 30;
    player.use_item(1);
    check(player.character()["Items"]["1"]["Amount"].get<int>() == before["1"]["Amount"].get<int>() - 1,
          "Potion use consumes exactly one item");
    player.last_second -= std::chrono::seconds(2);
    player.tick_second();
    check(player.properties["HP"].get<int>() > 30, "Original potion pulse restores health");
    player.character()["Items"]["9"] = {
        {"Name", "IDName00004590"}, {"Amount", 7}, {"Photo", 190103}, {"Cost", 0}};
    Items inventory(data, player.character());
    inventory.stow_supplies();
    check(!player.character()["Items"].contains("9") && inventory.owned("IDName00004590") == 7 &&
              !player.character()["Bags"]["8"].empty(),
          "Legacy provisions migrate to the ship hold without changing ownership");
    auto second = sword;
    second.erase("InstanceId");
    check(inventory.give(second, 1), "A second physical sword can be stored");
    auto &bag = inventory.slots(1);
    bool distinct = false;
    for (auto &item : bag)
        if (item["Name"] == sword["Name"] && item["InstanceId"] != id)
            distinct = true;
    check(distinct, "Two swords need distinct instance identities");
    Json reloaded = Json::parse(player.document.dump());
    check(reloaded == player.document, "Equipment, shortcuts, skills and cargo survive a JSON round trip");
    auto beginner = data.character_defaults;
    beginner["Name"] = "CppPrologue";
    beginner["Money"] = 0;
    beginner["Sailors"] = 0;
    beginner["CannonsLeft"] = 0;
    beginner["CannonsRight"] = 0;
    beginner["Ammunition"] = Json::object();
    beginner["Scene"] = data.prologue["DeckScene"];
    beginner["Position"] = data.prologue["DeckSpawn"];
    beginner["Prologue"] = {{"Step", "Captain"},
                            {"ShipReceived", false},
                            {"CannonsReceived", false},
                            {"AmmunitionPurchased", false}};
    Player novice(data, "novice");
    novice.document = {{"Characters", Json::array({beginner})}};
    novice.begin();
    int captain = data.prologue["Captain"];
    novice.talk(captain);
    for (int i = 0; i < 4; ++i)
        novice.choose_option(captain, 7000);
    check(novice.character()["Prologue"]["Step"] == "Ship" &&
              novice.character()["Money"] == data.prologue["FirstSilver"],
          "Original Captain pages and first funding transition");
    auto money = novice.character()["Money"];
    novice.choose_option(captain, 7000);
    check(novice.character()["Money"] == money, "Replayed prologue option cannot grant funding twice");
    int crew = data.prologue["Crew"];
    for (auto &n : data.npcs)
        if (n["Id"] == crew) {
            float x = n["X"], z = n["Z"];
            novice.motion = {x, z, x, z, 4};
            break;
        }
    novice.talk(crew);
    novice.choose_option(crew, 7000);
    novice.choose_option(crew, 7000);
    check(novice.character()["Prologue"]["Step"] == "Crew" && novice.character()["Sailors"].get<int>() > 0 &&
              novice.character()["Prologue"]["ShipReceived"] == true,
          "Original Crew ship grant and sailor state");
    novice.talk(crew);
    novice.choose_option(crew, 7000);
    novice.choose_option(crew, 7000);
    novice.choose_option(crew, 7001);
    check(novice.character()["Prologue"]["Step"] == "Provisions",
          "Crew dialogue advances only after sailors exist");
    for (auto &n : data.npcs)
        if (n["Id"] == crew) {
            novice.open_shop(n["Shop"]);
            break;
        }
    bool bought = false;
    for (auto it = novice.shop.begin(); it != novice.shop.end() && !bought; ++it)
        for (auto item = it.value().begin(); item != it.value().end(); ++item)
            if (item.value()["Name"] == "IDName00004590") {
                novice.buy(std::stoi(it.key()), std::stoi(item.key()), data.prologue["ProvisionCount"]);
                bought = true;
                break;
            }
    check(bought &&
              Items(data, novice.character()).owned("IDName00004590") ==
                  data.prologue["ProvisionCount"].get<int>() &&
              novice.character()["Prologue"]["Step"] == "ReturnToCaptain",
          "Buying original provisions loads the hold and advances the persistent prologue");
    std::cout << "PASS starter equipment/use/durability, potion pulses, cargo migration, physical identities "
                 "and Captain/Crew/provision prologue transitions\n";
}
