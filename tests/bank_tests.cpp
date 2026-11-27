#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/bank.hpp"
#include "vco/game/player.hpp"

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
void verify_bank(vco::Json settings) {
    using namespace vco;
    using namespace vco::game;
    Data data(settings);
    Player player(data, "native-bank");
    auto record = data.character_defaults;
    record["Name"] = "BankFixture";
    record["Money"] = 1900;
    record["Bank"] = 100;
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    const auto bank_npc = data.npc(101);
    check(bank_npc != nullptr, "Original bank fixture exists");
    player.enter_scene(bank_npc->at("Scene"), Vec3{bank_npc->at("X"), bank_npc->at("Y"), bank_npc->at("Z")});
    player.talk(101);
    player.checkpoint();
    const auto before = player.character();
    const auto show = protocol::script("BankMoneyInfo");
    for (const auto option : {2, 5, 6}) {
        player.output.clear();
        player.choose_option(101, option);
        check(player.character() == before && player.talking == 101,
              "Opening the bank, including legacy child options, never moves a fixed amount");
        check(player.output.size() == 4 && player.output.front() == protocol::script("CloseMenu") &&
                  player.output[1] == data.packets.properties(1, {{"Money", 1900}}) &&
                  player.output[2] == data.packets.properties(1, {{"BankMoney", 100}}) &&
                  player.output.back() == show,
              "Native bank closes dialogue and receives both current balances before opening");
    }

    bool chatted = false;
    player.chat = [&](const std::string &, int) { chatted = true; };
    // Native OK sends withdrawal first, then deposit; neither command needs an exchange target.
    player.handle(protocol::Writer(0x0b).cstring("EncashMoney 12").data);
    player.handle(protocol::Writer(0x0b).cstring("DepositMoney 37").data);
    check(!chatted && player.character()["Money"] == 1875 && player.character()["Bank"] == 125 &&
              player.properties["Money"] == 1875 && player.properties["BankMoney"] == 125,
          "Actual native text packets transfer selected amounts and refresh both displayed balances");
    player.checkpoint();
    const auto saved = player.character();
    Player reconnect(data, "bank-reconnect");
    reconnect.document = restart_database(player.document);
    reconnect.begin();
    check(reconnect.character() == saved && reconnect.properties["Money"] == 1875 &&
              reconnect.properties["BankMoney"] == 125,
          "Native bank balances and complete character state survive SQLite close/reopen");

    player.motion = {1000, 1000, 1000, 1000, 4};
    player.output.clear();
    bank::open(player);
    player.handle(protocol::Writer(0x0b).cstring("DepositMoney 20").data);
    player.handle(protocol::Writer(0x0b).cstring("EncashMoney 20").data);
    check(player.character() == saved &&
              std::find(player.output.begin(), player.output.end(), show) == player.output.end(),
          "A stale native bank window cannot open or transfer after leaving NPC reach");
}
} // namespace

void bank_tests() {
    auto config = game_fixture_settings();
    verify_bank(config);
    config["ClientProtocol"] = "bbo";
    if (const auto *resources = std::getenv("VCO_BBO_RESOURCE_PATH"))
        config["ResourcePath"] = resources;
    verify_bank(config);
    std::cout
        << "PASS beta and BBO bank panels, selected wire amounts, stale interaction and SQLite reconnect\n";
}
