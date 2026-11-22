#include "game_fixture.hpp"
#include "prologue_fixture.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
void skip_checkpoint(PrologueFixture &original, const std::string &step) {
    using namespace vco;
    PrologueFixture fixture(original.data, restart_database(original.player->document));
    fixture.step(step);
    check(fixture.letters() == 1, "Late skip fixture has the original pending letter");
    auto &p = *fixture.player;
    p.character()["Quests"].push_back({{"Id", 13}, {"Count", 0}, {"Date", "2026-11-20"}});
    auto completed = p.character()["CompletedQuests"], resources = fixture.resources();
    p.skip_prologue();
    p.skip_prologue();
    fixture.step("Skipped");
    check(fixture.letters() == 0 && p.character()["Quests"].size() == 1 &&
              p.character()["Quests"][0]["Id"] == 13 && p.character()["CompletedQuests"] == completed &&
              fixture.resources() == resources,
          "Skipping removes only pending letter and grants no resources or false completion");
    fixture.reload("Skipped");
    check(fixture.letters() == 0, "Abandoned letter stays absent after reconnect");
}
} // namespace
void prologue_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP complete native prologue: original scene resources not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "PrologueFixture";
    record["Money"] = 0;
    record["Sailors"] = 0;
    record["CannonsLeft"] = 0;
    record["CannonsRight"] = 0;
    record["Ammunition"] = Json::object();
    record["Scene"] = data.prologue["DeckScene"];
    record["Position"] = data.prologue["DeckSpawn"];
    record["Prologue"] = {{"Step", "Captain"},
                          {"ShipReceived", false},
                          {"CannonsReceived", false},
                          {"AmmunitionPurchased", false}};
    PrologueFixture f(data, {{"Characters", Json::array({record})}});
    check(data.prologue["Enabled"] && f.player->character()["Sailors"] == 0 &&
              f.player->character()["CannonsLeft"] == 0 && f.player->character()["CannonsRight"] == 0 &&
              f.player->character()["Ammunition"].empty(),
          "World entry cannot bypass original prologue crew and armament grants");
    for (auto words :
         std::vector<std::vector<std::string>>{{"NoviceToNext"}, {"NoviceToNext"}, {"NoviceToNext", "All"}})
        f.player->command(words);
    f.step("Captain");
    check(f.player->character()["Money"] == 0, "Hint navigation cannot grant captain money");
    int captain = data.prologue["Captain"], crew = data.prologue["Crew"],
        wright = data.prologue["Shipwright"];
    f.open(captain, "11");
    f.choose("-12", "12");
    f.choose("-13", "13");
    f.choose("-14", "14");
    int grant = f.choose("-15", "15");
    f.step("Ship");
    check(f.player->character()["Money"] == data.prologue["FirstSilver"],
          "Captain grants exactly first allowance");
    f.player->choose_option(captain, grant);
    check(f.player->character()["Money"] == data.prologue["FirstSilver"],
          "Replayed allowance does not duplicate money");
    f.reload("Ship");
    f.open(crew, "25");
    f.choose("-26", "26");
    int ship = f.choose("-27", "30");
    auto ships = f.player->character()["Fleet"].size();
    f.player->choose_option(captain, ship);
    f.player->choose_option(crew, ship);
    check(f.player->character()["Prologue"]["ShipReceived"] &&
              f.player->character()["Sailors"] == data.prologue["StartingSailors"] &&
              f.player->character()["Fleet"].size() == ships,
          "Wrong actor/replayed ship option cannot duplicate ship or sailors");
    f.reload("Crew");
    f.open(crew, "36");
    f.choose("-37", "37");
    f.choose("-38", "38");
    f.choose("-39", "43");
    f.choose("-44", "44");
    f.choose("-45", "45");
    f.choose("-46", "46");
    f.reload("Provisions");
    f.open(crew, "46");
    int provision = f.choose("-40002");
    f.player->motion = {100, 100, 100, 100, 4};
    f.player->choose_option(crew, provision);
    f.player->buy(23, 1, data.prologue["ProvisionCount"]);
    check(f.player->character()["Money"] == data.prologue["FirstSilver"] &&
              Items(data, f.player->character()).owned("IDName00004590") == 0,
          "Remote shop cannot buy initial provisions");
    f.open(crew, "46");
    f.choose("-40002");
    f.player->buy(23, 1, data.prologue["ProvisionCount"]);
    f.player->tick_tutorial();
    check(Items(data, f.player->character()).owned("IDName00004590") == 200 &&
              f.player->character()["Money"] == 0,
          "First allowance buys exactly two hundred original hold provisions");
    f.reload("ReturnToCaptain");
    f.open(crew, "49");
    f.option("-40002");
    f.option("-40005");
    f.open(captain, "56");
    int funding = f.choose("-57", "57");
    check(f.player->character()["Money"] == data.prologue["SecondSilver"],
          "Second captain allowance follows provision purchase");
    f.player->choose_option(captain, funding);
    check(f.player->character()["Money"] == data.prologue["SecondSilver"],
          "Replayed armament allowance cannot duplicate money");
    f.reload("Armament");
    {
        PrologueFixture recovery(data, restart_database(f.player->document));
        auto money = recovery.player->character()["Money"], sailors = recovery.player->character()["Sailors"];
        Items items(data, recovery.player->character());
        check(items.take_owned("IDName00004590", items.owned("IDName00004590")),
              "Recovery fixture exhausts actual supplies");
        recovery.open(crew, "50");
        recovery.option("-40002");
        recovery.option("-40005");
        recovery.choose("-40005", "38");
        check(recovery.player->character()["Money"] == money &&
                  recovery.player->character()["Sailors"] == sailors,
              "Later hiring does not repeat initial money/crew grant");
        recovery.open(crew, "50");
        recovery.choose("-40002");
        recovery.player->buy(23, 1, 1);
        check(items.owned("IDName00004590") == 1 &&
                  recovery.player->character()["Money"] == money.get<int>() - 2,
              "Crew still sells original provisions after initial provision stage");
        recovery.reload("Armament");
    }
    f.open(wright, "59");
    int cannons = f.choose("-60", "60");
    check(f.player->character()["CannonsLeft"] == 2 && f.player->character()["CannonsRight"] == 2,
          "Four original practice cannons mount evenly");
    f.choose("-61", "61");
    f.choose("-62", "62");
    f.choose("-63", "63");
    f.player->choose_option(wright, cannons);
    check(f.player->character()["CannonsLeft"].get<int>() +
                  f.player->character()["CannonsRight"].get<int>() ==
              data.prologue["CannonCount"],
          "Cannon replay does not add armament");
    f.choose("-40011");
    f.player->buy(20, 1, 10);
    f.player->tick_tutorial();
    check(
        f.player->character()["Ammunition"][data.sea_data["DefaultAmmunition"]["Name"].get<std::string>()] ==
                100 &&
            f.player->character()["Money"] == 200,
        "Ten original ammunition lots buy one hundred balls for three hundred silver");
    f.reload("Orders");
    f.open(captain, "68");
    f.choose("-69", "69");
    f.choose("-85", "84");
    f.choose("-85", "85");
    int letter = f.choose("-86");
    check(f.letters() == 1, "Captain orders record exactly one persistent letter task");
    f.player->choose_option(captain, letter);
    check(f.letters() == 1, "Replayed letter option cannot duplicate delivery task");
    f.reload("Departure");
    skip_checkpoint(f, "Departure");
    f.open(crew, "76");
    f.option("-40004");
    f.option("-40002");
    f.option("-40005");
    f.choose("-40004");
    check(f.player->scene == data.prologue["BattleScene"] && f.player->sea,
          "Crew launches original practice battle in ship mode");
    f.ship_kind(4);
    f.reload("Battle");
    skip_checkpoint(f, "Battle");
    check(f.player->leave_prologue_battle(), "Optional practice combat may be evaded through original exit");
    f.ship_kind(104);
    check(f.player->scene == data.prologue["HighSeasScene"] && f.player->sea,
          "Practice exit reaches original high-seas navigation scene");
    f.reload("HighSeas");
    skip_checkpoint(f, "HighSeas");
    {
        PrologueFixture birthplace(data, restart_database(f.player->document));
        auto resources = birthplace.resources();
        birthplace.player->command({"NoviceToNext", "All"});
        birthplace.step("Letter");
        check(
            birthplace.player->scene == 1024002 && !birthplace.player->sea && birthplace.letters() == 1 &&
                birthplace.resources() == resources,
            "Native birthplace button lands with letter and unchanged resources, without skipping tutorial");
        birthplace.player->command({"NoviceToNext", "All"});
        birthplace.reload("Letter");
    }
    f.player->motion = {-741, -367, -741, -367, 4};
    check(f.player->click_link(91702) && f.player->scene == 1024002 && !f.player->sea,
          "Original interactive dock marker reaches real starting port");
    f.reload("Letter");
    skip_checkpoint(f, "Letter");
    int recipient = data.prologue["Recipient"];
    auto npc =
        std::find_if(data.npcs.begin(), data.npcs.end(), [&](const Json &n) { return n["Id"] == recipient; });
    check(npc != data.npcs.end(), "Letter recipient exists");
    float x = npc->at("X"), z = npc->at("Z");
    f.player->motion = {x + 100, z + 100, x + 100, z + 100, 4};
    f.player->talk(recipient);
    check(f.letters() == 1, "Remote recipient cannot complete letter");
    f.player->motion = {x, z, x, z, 4};
    f.player->talk(recipient);
    f.player->tick_tutorial();
    f.step("Completed");
    check(f.letters() == 0 && f.player->character()["CompletedQuests"].size() == 1,
          "In-range delivery records completion once");
    auto money = f.player->character()["Money"];
    f.player->talk(recipient);
    check(f.player->character()["Money"] == money, "Reopened recipient cannot pay twice");
    f.reload("Completed");
    auto legacy = record;
    legacy["Prologue"] = nullptr;
    legacy["Scene"] = 1024001;
    legacy["Position"] = {15.4f, 23.16f, 6.9f};
    legacy["Money"] = 1234;
    legacy["Sailors"] = 7;
    legacy["CannonsLeft"] = 2;
    legacy["CannonsRight"] = 1;
    PrologueFixture old(data, {{"Characters", Json::array({legacy})}});
    auto old_resources = old.resources();
    old.player->skip_prologue();
    check(old.player->character()["Prologue"].is_null() && old.resources() == old_resources,
          "Legacy accounts cannot be enrolled or reset by skip");
    PrologueFixture skipped(data, {{"Characters", Json::array({record})}});
    skipped.open(captain, "11");
    skipped.choose("-12", "12");
    skipped.choose("-13", "13");
    skipped.choose("-14", "14");
    skipped.choose("-15", "15");
    auto early_resources = skipped.resources();
    early_resources.erase("Fleet");
    skipped.player->skip_prologue();
    skipped.player->skip_prologue();
    auto after_skip = skipped.resources();
    after_skip.erase("Fleet");
    check(after_skip == early_resources && skipped.player->character()["Fleet"].size() == 1 &&
              skipped.letters() == 0 && skipped.player->character()["CompletedQuests"].empty(),
          "Early skip grants no later money, armament, letter or false completion");
    skipped.reload("Skipped");
    std::cout
        << "PASS original native prologue dialogue, purchases, supply recovery, range/replay guards, ship "
           "stages, optional combat, letter, all reconnects, legacy accounts and late-stage skips\n";
}
