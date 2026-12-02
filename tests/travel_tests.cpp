#include "game_fixture.hpp"
#include "vco/game/items.hpp"
#include "vco/game/link_area.hpp"
#include "vco/game/player.hpp"
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void travel_tests() {
    using namespace vco;
    using namespace vco::game;
    LinkArea circle{{0, 0}, 3};
    auto crossing = circle.entry({-10, 0}, {10, 0});
    check(crossing && std::abs(*crossing - .35f) < 1e-6f, "Gate detection catches crossing between ticks");
    check(circle.entry({0, 0}, {0, 0}) == 0 && !circle.entry({10, 10}, {20, 20}),
          "Gate stationary and missed segments");
    Json links = {{"Links", Json::array({{{"Id", 1}, {"Scene", 2}, {"X", 5}, {"Z", 0}, {"Radius", 1}},
                                         {{"Id", 2}, {"Scene", 2}, {"X", 0}, {"Z", 0}, {"Radius", 1}}})}};
    check((*first_link(links, 2, {-5, 0}, {10, 0}))["Id"] == 2,
          "First gate is selected by entry fraction, not file order");
    check(first_link(links, 3, {-5, 0}, {10, 0}) == nullptr &&
              first_link(links, 2, {0, 0}, {0, 0}) == nullptr,
          "Other scenes and spawn inside a gate cannot trigger an automatic transition");
    auto resource = std::getenv("VCO_RESOURCE_PATH");
    if (!resource) {
        std::cout << "PASS link crossing geometry; original travel integration requires VCO_RESOURCE_PATH\n";
        return;
    }
    auto config = game_fixture_settings();
    config["ResourcePath"] = resource;
    Data data(config);
    auto record = data.character_defaults;
    record["Name"] = "CppTravel";
    record["Scene"] = 1024001;
    record["Position"] = {10, 23.16f, 15};
    Player player(data, "travel");
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    check(!player.click_link(91901), "A gate from another scene cannot be invoked");
    check(player.click_link(700), "Original city gate accepts a nearby approach");
    for (int i = 0; i < 1000 && player.scene == 1024001; ++i) {
        player.motion.started -= std::chrono::hours(1);
        player.tick_movement();
        player.tick_travel();
    }
    check(player.scene == 1024002 && player.character()["Scene"] == 1024002,
          "City gate reaches the original beach arrival and checkpoints it");
    auto at = player.motion.now();
    check(std::abs(at.x - 68) < .01f && std::abs(at.z + 74) < .01f, "Original gate arrival coordinates");
    player.travel(1024003, {330, 0, 625});
    check(player.sea && player.coast_exit(), "Original coastal PATH bounds enable the high sea exit");
    check(!player.ready_to_sail(), "No provisions prevents departure");
    check(Items(data, player.character()).give(player.product("IDName00004590", 20), 8),
          "Load provisions for voyage fixture");
    check(player.ready_to_sail(), "Original ship and cargo satisfy voyage readiness");
    check(player.leave_coast() && player.scene == 1000001, "Coastal exit reaches native ocean surface");
    at = player.motion.now();
    bool outside = false;
    for (auto &dock : data.links["Links"])
        if (dock["OceanDock"].get<bool>() && dock["Scene"] == player.scene &&
            dock["TargetScene"] == 1024003) {
            LinkArea harbour{{dock["X"], dock["Z"]}, dock["Radius"]};
            outside = !harbour.covers({at.x, at.z});
            player.motion = {dock["X"], dock["Z"], dock["X"], dock["Z"], 4};
            check(player.click_link(dock["Id"]) && player.scene == 1024003,
                  "Original ocean harbour returns to coastal waters");
            break;
        }
    check(outside, "Ocean arrival is outside harbour radius to prevent bouncing back");
    player.character()["ShipHull"] = 0;
    check(!player.ready_to_sail(), "Wrecked hull requires repair before sailing");

    player.travel(1032002, {125, 9.78822f, 106});
    check(player.click_link(744) && player.scene == 1032999,
          "Alexandria dock gate reaches the outskirts");
    check(player.click_link(745) && player.scene == 1032001 && player.character()["Scene"] == 1032001,
          "Alexandria outskirts gate reaches and saves the city scene");
    at = player.motion.now();
    check(std::abs(at.x - 33) < .01f && std::abs(at.z + 17) < .01f,
          "Outskirts gate uses the existing Alexandria city arrival");
    std::cout << "PASS native city/beach gate, coastal exit, ocean harbour, readiness, saved scene and "
                 "Alexandria outskirts return\n";
}
