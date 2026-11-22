#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "travel_fixture.hpp"
#include "vco/game/items.hpp"
#include <cmath>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void sea_travel_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP original two-harbour routes: native client scenes not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    check(data.scene(1000001).sea && data.scene(1000001).ocean && data.scene(1000003).sea &&
              data.scene(1000003).ocean,
          "Both original oceans override contradictory beta CITY metadata");
    check(!data.scene(1024002).sea && !data.scene(1032002).sea &&
              !data.scene(std::numeric_limits<int>::max()).path_frame,
          "Original mixed CITY/SEA ports remain land; missing maps inherit no bounds");
    auto &athens = fixture_link(data, 1000001, 1024003), &alex = fixture_link(data, 1000001, 1032003);
    auto ocean = data.navigation(1000001);
    check(bool(ocean), "Original ocean uses its water geometry");
    for (const Json *dock : {&athens, &alex}) {
        auto at = ocean->nearest_center({(*dock)["X"], (*dock)["Z"]}, (*dock)["Radius"]);
        check(at && std::abs(at->y) < .001f &&
                  std::hypot(at->x - dock->at("X").get<float>(), at->z - dock->at("Z").get<float>()) >
                      dock->at("Radius").get<float>(),
              "Both original harbour arrivals lie on water outside entry radius");
    }
    for (int id : {120, 2000574}) {
        auto npc =
            std::find_if(data.npcs.begin(), data.npcs.end(), [&](const Json &n) { return n["Id"] == id; });
        check(npc != data.npcs.end() && npc->at("Shop").contains("23"),
              "Both original Docker provision shops use native material shop view");
    }
    auto record = data.character_defaults;
    record["Name"] = "SeaTravelFixture";
    record["Scene"] = 1024002;
    record["Position"] = {-12, 3.51f, -41};
    record["Money"] = 777;
    record["Sailors"] = 10;
    record["RulesVersion"] = 1;
    record["Items"] = {{"1", {{"Name", "IDName00004590"}, {"Amount", 200}}}};
    record["Prologue"] = {{"Step", "Completed"}};
    Player p(data, "sea-travel");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    p.sail_off();
    check(p.scene == 1024003 && p.sea && !data.scene(p.scene).ocean && !p.coast_exit(),
          "Athens departure spawns original coastal ship away from ocean exit");
    p.command({"LeaveGroup"});
    check(p.scene == 1024003, "Forged coast exit command at landing cannot teleport");
    auto bounds = *data.scene(1024003).path_frame;
    float edge_x = bounds.x + 1, edge_z = bounds.z + bounds.height / 2;
    p.move_to({{edge_x, edge_z}});
    check(!p.coast_exit(), "Requested boundary destination is not yet an arrived ocean exit");
    fixture_position(p, edge_x, edge_z);
    p.refresh_exit(true);
    check(p.coast_exit() && std::find(p.output.begin(), p.output.end(),
                                      protocol::script("CanLeaveGroup 1")) != p.output.end(),
          "Arrived boundary enables original leave-group button");
    p.command({"LeaveGroup"});
    check(p.scene == 1000001 && p.sea && data.scene(p.scene).ocean,
          "Leaving coast spawns ocean rather than land actor");
    auto ocean_save = restart_database(p.document);
    auto expected = ocean->nearest_center({athens["X"], athens["Z"]}, athens["Radius"]);
    auto &saved = ocean_save["Characters"][0];
    check(saved["Scene"] == 1000001 && std::abs(saved["Position"][0].get<float>() - expected->x) <= .005f &&
              saved["Position"][1] == 0 && std::abs(saved["Position"][2].get<float>() - expected->z) <= .005f,
          "Ocean arrival checkpoints original water coordinates before logout");
    bool ocean_actor = false;
    for (auto &packet : p.output)
        if (packet.size() >= 15 && protocol::Reader(packet).u16() == 7 &&
            protocol::Reader(packet).seek(2).u32() == 1 && packet[10] == 104)
            ocean_actor = true;
    check(ocean_actor, "Original ocean self actor uses native kind0x68");
    p.click_link(alex["Id"]);
    check(p.scene == 1000001, "Distant second harbour click first approaches across ocean");
    p.command({"3DST", std::to_string(alex["X"].get<float>()), std::to_string(alex["Z"].get<float>())});
    check(p.scene == 1000001, "Forged stop cannot impersonate arrival at Alexander");
    fixture_position(p, alex["X"], alex["Z"]);
    p.click_link(alex["Id"]);
    check(p.scene == 1032003 && p.sea && !data.scene(p.scene).ocean,
          "Alexander harbour loads its own coastal ship map");
    p.sail_off();
    check(p.scene == 1032003, "Distant disembark request first sails to landing");
    auto &landing = fixture_link(data, 1032003, 1032002);
    fixture_position(p, landing["X"], landing["Z"]);
    p.click_link(landing["Id"]);
    check(p.scene == 1032002 && !p.sea, "Alexander landing returns to native land mode");
    auto &city = fixture_link(data, 1032002, 1032001);
    p.click_link(city["Id"]);
    check(p.scene == 1032002, "Distant city gate cannot teleport from dock");
    fixture_position(p, city["X"], city["Z"]);
    p.click_link(city["Id"]);
    auto city_save = restart_database(p.document);
    check(p.scene == 1032001 && city_save["Characters"][0]["Scene"] == 1032001,
          "Alexander city arrival persists immediately");
    check(p.character()["Money"] == 777 && Items(data, p.character()).owned_in(8, "IDName00004590") == 200 &&
              p.character()["Quests"].empty() && p.character()["CompletedQuests"].empty() &&
              p.character()["Prologue"]["Step"] == "Completed",
          "Travel preserves money, hold, quests and prologue progress");
    Player reconnect(data, "city-travel-reconnect");
    reconnect.document = city_save;
    reconnect.begin();
    check(reconnect.scene == 1032001 && !reconnect.sea,
          "Database reconnect retains destination city and land mode");
    auto &port = fixture_link(data, 1032001, 1032002);
    fixture_position(p, port["X"], port["Z"]);
    p.click_link(port["Id"]);
    p.sail_off();
    check(p.scene == 1032003 && p.character()["LastPort"] == 1032002,
          "Departure from Alexander updates original rescue port");
    bounds = *data.scene(1032003).path_frame;
    fixture_position(p, bounds.x + 1, bounds.z + bounds.height / 2);
    p.attacked_at = Clock::now();
    p.command({"LeaveGroup"});
    check(p.scene == 1032003, "Coast departure cannot bypass original combat lock");
    Player back(data, "ocean-travel-reconnect");
    back.document = ocean_save;
    back.begin();
    check(back.sea && data.scene(back.scene).ocean, "Reconnect in ocean cannot spawn land player");
    back.click_link(athens["Id"]);
    check(back.scene == 1000001, "Original ocean spawn still approaches Athens entry before entering");
    fixture_position(back, athens["X"], athens["Z"]);
    back.click_link(athens["Id"]);
    fixture_position(back, 370, 280);
    back.sail_off();
    check(back.scene == 1024002 && !back.sea,
          "Original return route reaches Athens port through offshore landing");
    std::cout << "PASS original sea travel: ocean classification, two harbour routes, arrival guards, combat "
                 "lock and persistent destination checkpoints\n";
}
