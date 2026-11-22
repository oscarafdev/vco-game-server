#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "travel_fixture.hpp"
#include "vco/game/link_area.hpp"
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void travel_gate_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP original gate regression: native client scenes not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    auto record = data.character_defaults;
    record["Name"] = "GateFixture";
    record["Scene"] = 1024001;
    record["Position"] = {7, 23.16f, 14};
    record["Money"] = 1110;
    record["Sailors"] = 30;
    record["Items"] = {{"1", {{"Name", "IDName00004590"}, {"Amount", 100}}}};
    record["Prologue"] = {{"Step", "Completed"}};
    Player p(data, "gates");
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    for (int id : {700, 701, 702, 703, 708}) {
        auto marker = std::find_if(data.links["Links"].begin(), data.links["Links"].end(),
                                   [&](const Json &l) { return l["Id"] == id; });
        check(marker != data.links["Links"].end() && marker->at("HasObject"),
              "Original Athens exits have native visible markers");
    }
    auto &gate = fixture_link(data, 1024001, 1024002);
    bool created = false;
    for (auto &packet : p.output)
        if (packet.size() == 15) {
            protocol::Reader r(packet);
            if (r.u16() == 7 && r.u32() == 700) {
                r.seek(10);
                created = r.u8() == 7 && r.u32() == gate["Model"];
            }
        }
    check(created, "City exit actually emits its native door actor");
    auto crossed = first_link(data.links, 1024001, {7, 14}, {7, 30});
    check(crossed && (*crossed)["Id"] == 700, "Gate sweep recognizes a destination beyond the actual gate");
    check(!first_link(data.links, 1024001, {8, 18}, {8, 18}),
          "Standing beside original Skill Tutor does not trigger nearby gate");
    p.move_to({{7, 30}});
    check(p.scene == 1024001, "Requesting a gate crossing does not teleport before arrival");
    arrive_fixture_route(p, 1024001);
    check(p.scene == 1024002 && restart_database(p.document)["Characters"][0]["Scene"] == 1024002,
          "Swept gate transition checkpoints actual beach destination");
    p.travel(1024001, {7, 23.16f, 14});
    p.move_to({{7, 30}});
    p.move_to({{20, 14}});
    arrive_fixture_route(p, 1024001);
    check(p.scene == 1024001, "Changing direction cancels previous gate approach");
    p.travel(1024001, {7, 23.16f, 14});
    p.move_to({{7, 30}});
    p.command({"3DST", "7", "21"});
    p.tick_travel();
    check(p.scene == 1024001, "Forged client stop at gate cannot impersonate arrival");
    p.travel(1024003, {255.83f, 0, 298.64f});
    p.click_link(708);
    check(p.scene == 1024003, "Clicking original landing from saved distant ship position first sails there");
    arrive_fixture_route(p, 1024003);
    check(p.scene == 1024002 && !p.sea, "Native beach marker disembarks only after approach");
    p.sail_off();
    check(p.scene == 1024003, "Native departure returns to Athens offshore");
    auto exit = std::find_if(data.links["Links"].begin(), data.links["Links"].end(), [&](const Json &l) {
        return l["Scene"] == p.scene && l["OceanExit"].get<bool>();
    });
    check(exit != data.links["Links"].end(), "Visible high-seas exit exists");
    p.click_link(exit->at("Id"));
    check(p.scene == 1024003, "High-seas marker from harbour first sails to coast boundary");
    arrive_fixture_route(p, 1024003);
    check(p.scene == 1000001 && p.sea && p.character()["Money"] == 1110,
          "Visible coast exit reuses original ocean arrival without changing money");
    std::cout << "PASS original travel gates: native markers, swept crossing, actual arrival, cancellation, "
                 "forged stops, beach and high-seas approaches\n";
}
