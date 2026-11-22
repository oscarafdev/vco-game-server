#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/shortcuts.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void shortcut_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    auto profile = data.creation.at("InitialShortcuts");
    check(!profile.empty(), "Original beta starting profile exists");
    for (auto &entry : profile) {
        if (entry.at("Name") == "IDName00006822")
            check(entry.at("Kind") == -6, "Original Repair provider is -6");
        if (entry.at("Name") == "AutoCannon")
            check(entry.at("Kind") == -3, "Original cannon provider is -3");
    }
    auto wire = data.packets.table_rows("Shortcut", Json::array({{2, -6, "IDName00006822"}}));
    check(protocol::Reader(wire).seek(7).u32() == std::uint32_t(-6),
          "Signed function kind survives native unsigned field");
    auto fresh = data.character_defaults;
    fresh["Name"] = "ShortcutFixture";
    fresh["Scene"] = 1024002;
    fresh["Position"] = {45.4f, 5.09f, -16.2f};
    fresh["Money"] = 1234;
    fresh["Shortcuts"] = Json::object();
    fresh["StarterShortcutsInitialized"] = false;
    check(data.initialize(fresh) && fresh.at("Shortcuts") == profile,
          "Fresh empty bar copies every original action to its configured slot");
    auto stable = fresh;
    check(!data.initialize(fresh) && fresh == stable,
          "Starting bar initialization is a no-op on second application");
    fresh["Shortcuts"]["0"]["Name"] = "ONLY_THIS_CHARACTER";
    check(data.creation.at("InitialShortcuts") == profile,
          "Mutable shortcut entries are not shared with original profile");
    auto custom = stable;
    custom["StarterShortcutsInitialized"] = false;
    custom["Shortcuts"] = {{"7", {{"Kind", 3}, {"Name", "KEEP"}}}};
    custom["ShortcutPage"] = 2;
    data.initialize(custom);
    check(custom.at("Shortcuts").size() == 1 && custom.at("Shortcuts").at("7").at("Name") == "KEEP" &&
              custom.at("ShortcutPage") == 2,
          "Existing custom bar and selected page are preserved");
    Player p(data, "shortcut-session");
    p.document = {{"Characters", Json::array({stable})}};
    p.begin();
    p.output.clear();
    check(data.gesture("sitting") >= 0 && data.gesture("standing") >= 0, "Rest uses native beta animations");
    p.command({"AskSit"});
    check(p.sitting, "Original Rest command sits down");
    p.command({"AskSit"});
    check(!p.sitting, "Rest toggles back to standing");
    p.command({"AskSit"});
    p.move_to({{45.4f, -16.2f}});
    check(!p.sitting, "Walking cancels resting");
    p.properties["HP"] = 0;
    p.command({"AskSit"});
    check(!p.sitting, "Defeated character cannot rest");
    p.properties["HP"] = p.properties["MaxHP"];
    p.command({"RemoveShortcut", "0"});
    auto remaining = p.character().at("Shortcuts");
    check(remaining.size() == profile.size() - 1 && !remaining.contains("0"),
          "Removal removes exactly one native table row");
    p.travel(1024001, {35, 4.76f, -86});
    p.travel(1024002, {45.4f, 5.09f, -16.2f});
    check(p.character().at("Shortcuts") == remaining, "Scene changes never refill removed shortcuts");
    auto table = data.packets.table_rows("Shortcut", shortcut_rows(remaining));
    check(std::count(p.output.begin(), p.output.end(), table) >= 3,
          "Removal and both scene changes resend original shortcut table");
    p.checkpoint();
    Player reconnect(data, "shortcut-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    check(reconnect.character().at("Shortcuts") == remaining && reconnect.character().at("Money") == 1234,
          "Real SQLite reconnect preserves bar removals and money");
    reconnect.travel(
        data.prologue["BattleScene"],
        {data.prologue["BattleSpawn"][0], data.prologue["BattleSpawn"][1], data.prologue["BattleSpawn"][2]});
    reconnect.command({"AskSit"});
    check(reconnect.sea && !reconnect.sitting, "Land rest cannot run aboard a ship");
    // Native RemoveShortcut carries a row index, not the saved slot identifier.
    auto &bar = p.character()["Shortcuts"];
    bar = {{"10", {{"Kind", 0}, {"Name", "TENTH"}}},
           {"2", {{"Kind", 0}, {"Name", "SECOND"}}},
           {"7", {{"Kind", 0}, {"Name", "SEVENTH"}}}};
    p.output.clear();
    p.send_shortcuts();
    check(p.output.back() ==
              data.packets.table_rows("Shortcut",
                                      Json::array({{2, 0, "SECOND"}, {7, 0, "SEVENTH"}, {10, 0, "TENTH"}})),
          "Native rows follow numeric slot order beyond nine");
    p.command({"RemoveShortcut", "1"});
    check(bar.size() == 2 && !bar.contains("7") && bar.contains("10"),
          "Sparse second row removes its numerically ordered saved slot");
    auto before = bar;
    p.command({"RemoveShortcut", "-1"});
    p.command({"RemoveShortcut", "99"});
    check(bar == before, "Invalid native rows cannot remove another slot");
    p.command({"RemoveShortcut", "0"});
    p.command({"RemoveShortcut", "0"});
    check(bar.empty(), "Repeated first-row removal clears an intentionally empty bar");
    p.checkpoint();
    Player empty(data, "empty-reconnect");
    empty.document = restart_database(p.document);
    empty.begin();
    check(empty.character().at("Shortcuts").empty() && empty.character().at("StarterShortcutsInitialized"),
          "Intentionally empty bar stays empty after durable reconnect");
    std::cout << "PASS original starting shortcuts, signed providers, custom bars, rest, numeric row "
                 "ordering, sparse removal, scene refresh and durable reconnect\n";
}
