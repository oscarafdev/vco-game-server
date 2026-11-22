#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include <limits>
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void naval_tutorial_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP full original naval guide: coastal scene/PATH not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    auto rules = data.tutorial_rules;
    auto record = data.character_defaults;
    record["Name"] = "NavalFixture";
    record["Scene"] = rules.at("PortScene");
    record["Money"] = 1182;
    record["RulesVersion"] = 1;
    record["ShipHull"] = 1;
    record["ShipSail"] = 0;
    record["Sailors"] = 0;
    record["Tutorial"] = {{"Step", "Completed"}, {"Kills", 2}};
    Player p(data, "naval-guide-session");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.tutorial_scene_loaded();
    auto &c = p.character();
    auto &naval = c["Tutorial"]["Naval"];
    Items items(data, c);
    check(naval.at("Step") == "Shipwright" && c.at("Tutorial").at("Kills") == 2,
          "Completed original land guide unlocks naval chapter without resetting its progress");
    p.sail_off();
    check(!p.sea, "A wreck cannot depart");
    p.repair_ship();
    p.change_sailors(10);
    check(c.at("ShipHull") == 1 && c.at("Sailors") == 0,
          "Distant original shipyard commands cannot repair or hire crew");
    auto approach = [&](int id) {
        auto npc = std::find_if(data.npcs.begin(), data.npcs.end(),
                                [&](const Json &entry) { return entry.at("Id") == id; });
        check(npc != data.npcs.end(), "Original naval guide NPC exists");
        float x = npc->at("X"), z = npc->at("Z");
        p.motion = {x, z, x, z, 4};
        p.talk(id);
    };
    approach(rules.at("ShipwrightId"));
    p.repair_ship();
    check(!p.ready_to_sail(), "Repaired empty ship still requires healthy crew");
    p.change_sailors(10);
    p.tick_tutorial();
    check(naval.at("ShipwrightVisited") && naval.at("Step") == "Provisions" && c.at("Sailors") == 10,
          "Real original shipyard services satisfy the guide inspection");
    check(!p.ready_to_sail(), "Crew does not replace missing provisions");
    int docker = rules.at("DockerId");
    p.talking = docker;
    p.buy_voyage_provisions(docker);
    check(items.owned("IDName00004590") == 0 && c.at("Money") == 1182,
          "Forged distant provisions option neither spends money nor grants food");
    approach(docker);
    c["Money"] = 0;
    p.set("Money", 0);
    p.buy_voyage_provisions(docker);
    check(items.owned("IDName00004590") == 0 && naval.at("Step") == "Provisions",
          "Failed original purchase cannot advance the guide");
    c["Money"] = 1182;
    p.set("Money", 1182);
    p.choose_option(docker, rules.at("ProvisionsOption"));
    int loaded = items.owned("IDName00004590");
    check(loaded == 24 && c.at("Money") == 1182 - loaded * p.shop_price("IDName00004590"),
          "Original daily provisions use actual shop price, inventory and debit");
    check(naval.at("Step") == "Departure", "Paid supplies unlock departure");
    int paid = c.at("Money");
    p.buy_voyage_provisions(docker);
    check(items.owned("IDName00004590") == loaded && c.at("Money") == paid,
          "Repeated request never refills sufficient supplies or charges twice");
    p.sail_off();
    check(p.sea && p.scene == 1024003, "Prepared original ship enters Athens Offshore");
    p.tutorial_scene_loaded();
    check(naval.at("Step") == "Sailing", "Native offshore scene load starts original sailing objective");
    auto at = p.motion.now();
    p.command({"/tp", std::to_string(at.x + 100), std::to_string(at.z)});
    p.tick_tutorial();
    check(naval.at("Distance") == 0, "Original teleport command cannot count as sailing");
    p.move_to({{at.x + 120, at.z}});
    p.tick_tutorial();
    check(naval.at("Step") == "Sailing", "Distant destination cannot instantly complete real sailing");
    p.motion.speed = 2000;
    p.motion.started -= std::chrono::milliseconds(25);
    p.tick_tutorial();
    check(naval.at("Distance").get<float>() >= 19,
          "Actual travelled motion contributes partial original sailing distance");
    p.checkpoint();
    auto partial = restart_database(p.document).at("Characters")[0].at("Tutorial").at("Naval");
    check(partial.at("Distance").get<float>() >= 19 && partial.at("Step") == "Sailing" &&
              partial.at("ShipwrightVisited"),
          "Partial sailing distance and inspection survive a real durable checkpoint");
    p.move_to({{at.x + 160, at.z}});
    p.motion.speed = 2000;
    p.motion.started -= std::chrono::milliseconds(25);
    p.tick_tutorial();
    check(naval.at("Step") == "Return" && naval.at("Distance") == rules.at("NavalDistance"),
          "Fifty real sailed units unlock original return objective");
    p.sail_off();
    check(p.sea, "Returning from far away approaches landing instead of teleporting ashore");
    auto landing =
        std::find_if(data.links.at("Links").begin(), data.links.at("Links").end(), [&](const Json &link) {
            return link.at("Scene") == p.scene && link.at("TargetScene") == rules.at("PortScene");
        });
    check(landing != data.links.at("Links").end(), "Original landing link exists");
    p.command({"/tp", std::to_string(landing->at("X").get<float>()),
               std::to_string(landing->at("Z").get<float>())});
    p.click_link(landing->at("Id"));
    p.tutorial_scene_loaded();
    check(!p.sea && naval.at("Step") == "Completed" && c.at("Money") == paid,
          "Returning afloat completes the original guide without an extra reward");
    check(std::find(p.output.begin(), p.output.end(),
                    protocol::system_message(data.text("naval.completed", ""), 1)) != p.output.end(),
          "Landing automatically displays the original completion notice");
    p.show_tutorial();
    p.show_tutorial();
    check(c.at("Money") == paid, "Reviewing completed original guide never pays a reward");
    p.checkpoint();
    Player reconnect(data, "naval-guide-reconnect");
    reconnect.document = restart_database(p.document);
    reconnect.begin();
    reconnect.tutorial_scene_loaded();
    check(reconnect.character().at("Tutorial").at("Naval").at("Step") == "Completed" &&
              reconnect.character().at("Money") == paid,
          "Naval guide completion persists through actual SQLite reconnect");
    auto reset = rules.at("NavalProgress");
    reset["Step"] = "Departure";
    reset["ShipwrightVisited"] = true;
    tutorial::reconcile(reset, {true, true, true, 0, 24});
    check(reset.at("Step") == "Provisions",
          "Losing provisions restores original outstanding preparation objective");
    reset["Step"] = "Return";
    check(!tutorial::returned(reset, true, false),
          "Rescued wreck cannot finish the original practice voyage");
    reset["Step"] = "Sailing";
    check(!tutorial::sailed(reset, std::numeric_limits<float>::quiet_NaN(), rules),
          "Invalid distance cannot advance the guide");
    std::cout << "PASS original naval guide: bound shipyard, crew, real provisions/departure/motion, partial "
                 "checkpoint, landing, automatic notice, no extra reward and SQLite reconnect\n";
}
