#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "prologue_fixture.hpp"
#include "vco/game/native_ini.hpp"
#include "vco/game/player.hpp"
#include "vco/game/prologue_progress.hpp"

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace

void bbo_tutorial_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = game_fixture_settings();
    config["ClientProtocol"] = "bbo";
    const auto original = std::getenv("VCO_BBO_RESOURCE_PATH");
    if (original)
        config["ResourcePath"] = original;
    Data data(config);
    Json document = {{"Characters", Json::array({data.character_defaults})}};
    auto &character = document["Characters"][0];
    character["Name"] = "BboGuideFixture";
    character["Scene"] = 1900002;
    character["Position"] = data.prologue["DeckSpawn"];
    for (const auto &[step, page] : std::vector<std::pair<std::string, int>>{{"Captain", 0},
                                                                             {"Ship", 1},
                                                                             {"Crew", 2},
                                                                             {"Provisions", 3},
                                                                             {"ReturnToCaptain", 5},
                                                                             {"Armament", 6},
                                                                             {"Orders", 7},
                                                                             {"Departure", 8},
                                                                             {"Battle", 10},
                                                                             {"HighSeas", 11}}) {
        character["Prologue"] = {{"Step", step}, {"ShipReceived", step != "Captain"}};
        Player player(data, "guide-fixture");
        player.document = restart_database(document);
        player.begin();
        const auto before = player.character();
        const auto expected = protocol::script("NewTask " + std::to_string(page));
        for (const auto &command : std::vector<std::vector<std::string>>{{"/tutorial"},
                                                                         {"NoviceToNext"},
                                                                         {"NoviceToNext", "All", "extra"},
                                                                         {"NoviceToNext", "invalid"}}) {
            player.output.clear();
            player.command(command);
            check(std::find(player.output.begin(), player.output.end(), expected) != player.output.end(),
                  "Original BBO guide renders the page derived from saved gameplay progress");
            check(player.character() == before,
                  "Guide navigation cannot advance gameplay, bypass dialogue or duplicate rewards");
        }
    }
    for (const auto &step : {"Letter", "Completed", "Skipped", "Unknown"}) {
        Player player(data, "closed-guide");
        player.document = document;
        player.character()["Prologue"]["Step"] = step;
        check(player.show_bbo_tutorial() && player.output.empty(),
              "BBO never reopens page zero after completion or emits invented legacy guide text");
    }
    check(protocol::client_scene_id(protocol::ClientVariant::BountyBay, 1900007) == 1900001 &&
              protocol::client_scene_id(protocol::ClientVariant::VcoBeta, 1900007) == 1900007 &&
              protocol::client_scene_id(protocol::ClientVariant::BountyBay, 1000002) == 1000002,
          "Only the evidenced practice battlefield alias is resolved; missing maps are not guessed");
    if (original || std::getenv("VCO_RESOURCE_PATH")) {
        character = new_prologue_character(data, "BboGuideFixture");
        PrologueFixture fixture(data, document);
        fixture.open(data.prologue["Captain"], "11");
        fixture.choose("-12", "12");
        fixture.choose("-13", "13");
        fixture.choose("-14", "14");
        const auto allowance = fixture.choose("-15", "15");
        fixture.step("Ship");
        const auto page = protocol::script("NewTask 1");
        check(std::find(fixture.player->output.begin(), fixture.player->output.end(), page) !=
                  fixture.player->output.end(),
              "Actual captain dialogue immediately refreshes the native guide after the saved transition");
        const auto money = fixture.player->character()["Money"];
        fixture.player->choose_option(data.prologue["Captain"], allowance);
        fixture.player->command({"NoviceToNext"});
        check(fixture.player->character()["Money"] == money && money == data.prologue["FirstSilver"],
              "Guide refresh and replayed captain choices do not repeat the allowance");
        fixture.reload("Ship");
        fixture.player->output.clear();
        fixture.player->handle(protocol::Writer(15).data);
        check(std::find(fixture.player->output.begin(), fixture.player->output.end(), page) !=
                  fixture.player->output.end(),
              "Original scene-load request restores the same guide page after SQLite reconnect");
        auto before_return = fixture.resources();
        before_return.erase("Fleet");
        const auto completed = fixture.player->character()["CompletedQuests"];
        fixture.player->command({"NoviceToNext", "All"});
        auto after_return = fixture.resources();
        after_return.erase("Fleet");
        fixture.step("Skipped");
        check(fixture.player->scene == data.config["World"]["StartScene"] && after_return == before_return &&
                  fixture.player->character()["CompletedQuests"] == completed,
              "Native Go to birthplace abandons practice through the existing route without rewards");
        fixture.player->command({"NoviceToNext", "All"});
        fixture.reload("Skipped");
    }
    if (original) {
        const auto path = resolve_case(original, "ini/window/newplayertask.ini");
        const auto sections = read_native_ini(path);
        for (int page = 0; page < 12; ++page) {
            const auto found = std::find_if(sections.begin(), sections.end(), [&](const auto &section) {
                return section.name == std::to_string(page);
            });
            check(found != sections.end() && !found->entries.empty() &&
                      found->entries.front().first == "text" && !found->entries.front().second.empty(),
                  "All native BBO guide pages exist in the unmodified client resource");
        }
        Player player(data, "battle-reconnect");
        player.document = restart_database(document);
        player.character()["Scene"] = 1900007;
        player.character()["Position"] = {0, 0, 0};
        player.character()["Prologue"]["Step"] = "Battle";
        player.begin();
        check(player.scene == 1900007 && player.character()["Scene"] == 1900007 &&
                  data.scene(1900007).exists && data.navigation(1900007),
              "Stored practice scene reconnects using original BBO resources without rewriting progress");
        const auto entry = protocol::Writer(3).u32(42).u32(1).u32(0).u32(1900001).data;
        check(std::find(player.output.begin(), player.output.end(), entry) != player.output.end(),
              "BBO receives the battlefield identifier actually included in its installation");
        const auto before = player.character();
        check(!data.scene(1000002).exists && player.leave_prologue_battle() && player.character() == before &&
                  player.scene == 1900007,
              "Missing legacy high-seas resource cannot strand saved progress or crash the client");
        player.lose_ship("fixture");
        check(player.scene == 1900007 && player.character()["Prologue"]["Step"] == "Battle" &&
                  !player.character()["ShipRecovery"].is_null(),
              "Sinking uses existing port recovery when the dedicated practice rescue map is absent");
        Player recovered(data, "battle-recovery-reconnect");
        recovered.document = restart_database(player.document);
        recovered.begin();
        check(recovered.scene != 1000002 && data.scene(recovered.scene).exists &&
                  recovered.character()["ShipRecovery"].is_null() &&
                  recovered.character()["Prologue"]["Step"] == "Battle",
              "Port recovery survives SQLite restart without falsely completing the pending tutorial");
    }
    std::cout << "PASS BBO native guide, authoritative stages, SQLite reconnect and scene compatibility\n";
}
