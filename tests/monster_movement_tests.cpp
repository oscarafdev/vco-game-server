#include "game_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <cmath>
#include <thread>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void monster_movement_tests() {
    using namespace vco;
    using namespace vco::game;
    if (!std::getenv("VCO_RESOURCE_PATH")) {
        std::cout << "SKIP original monster PATH checks: client resources not mounted\n";
        return;
    }
    Data data(game_fixture_settings());
    Point origin{15.4f, 6.9f}, destination{50.91483f, -64.596214f};
    float distance = std::hypot(destination.x - origin.x, destination.z - origin.z);
    Point direction{(destination.x - origin.x) / distance, (destination.z - origin.z) / distance};
    auto record = data.character_defaults;
    record["Name"] = "FleeMovementFixture";
    record["Scene"] = 1024001;
    record["Position"] = {origin.x - direction.x, 23.16f, origin.z - direction.z};
    record["Prologue"] = {{"Step", "Completed"}};
    auto player = std::make_shared<Player>(data, "flee");
    player->object = 1001;
    player->document = {{"Characters", Json::array({record})}};
    player->begin();
    data.world->join(player);
    Json definition = data.monsters.front();
    definition.update({{"Id", 99001},
                       {"Name", "FleeFixture"},
                       {"Scene", 1024001},
                       {"X", origin.x},
                       {"Y", 23.16f},
                       {"Z", origin.z},
                       {"Hp", 100},
                       {"Flees", true},
                       {"Aggressive", false},
                       {"Gold", 0},
                       {"LootTable", ""}});
    data.monsters.push_back(definition);
    data.rules["Combat"]["FleeDistance"] = distance;
    data.rules["Combat"]["HitFloorPercent"] = 100;
    data.rules["Combat"]["DamageSpreadPercent"] = 0;
    data.rules["Character"]["RegenerationSeconds"] = 1;
    auto &state = data.world->monster(definition);
    state.hp = 1;
    state.target = player->session;
    data.world->tick();
    check(state.fled && state.motion && !state.route.empty(),
          "Existing wounded-monster rule starts a timed multi-leg flee around original obstacles");
    check(std::hypot(state.x - origin.x, state.z - origin.z) < distance / 2,
          "Requesting a flee does not teleport authoritative monster coordinates");
    player->output.clear();
    data.world->show(*player, definition);
    bool placed = false;
    for (auto &packet : player->output)
        if (packet.size() == 36 && protocol::Reader(packet).u16() == 0x2a) {
            protocol::Reader r(packet);
            r.seek(2);
            if (r.u32() != 99001)
                continue;
            float x = r.f32();
            r.seek(20);
            float target = r.f32();
            placed = x == state.x && target == state.motion->destination_x;
        }
    check(placed,
          "Joining observers receive current coordinates and active leg rather than final flee coordinates");
    auto finish = [&](Point previous) {
        auto navigation = data.navigation(1024001);
        for (int i = 0; state.motion && i < 100; ++i) {
            check(navigation->covers(previous, {state.motion->destination_x, state.motion->destination_z},
                                     state.y),
                  "Every fleeing/returning monster leg satisfies original PATH and walk surface");
            state.motion->started -= std::chrono::hours(1);
            data.world->tick();
            previous = {state.x, state.z};
        }
        check(!state.motion && state.route.empty(),
              "Monster consumes every route leg without sticking at a waypoint");
    };
    finish(origin);
    check(state.fled && std::hypot(state.x - destination.x, state.z - destination.z) < .001f,
          "Flee arrival reaches exact requested endpoint");
    state.hp = 99;
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    data.world->tick();
    check(!state.fled && state.motion, "Original regeneration starts a routed return home");
    finish(destination);
    check(state.x == origin.x && state.z == origin.z,
          "Return reaches original spawn through connected route");
    state.hp = 1;
    state.target = player->session;
    std::this_thread::sleep_for(std::chrono::milliseconds(1050));
    data.world->tick();
    check(state.fled && state.motion, "Death cancellation scenario starts with an active monster leg");
    state.hp = 1;
    player->motion = {state.x, state.z, state.x, state.z, 4};
    player->start_attack(99001);
    check(state.dead && !state.motion && state.route.empty(),
          "Killing a moving monster cancels its active and queued interpolation");
    Point dead{state.x, state.z};
    data.world->tick();
    check(dead == Point{state.x, state.z}, "Dead monsters cannot continue stale movement before respawn");
    data.world->leave(player->session);
    std::cout << "PASS original monster timed flee, native PATH detours, joining observers, routed recovery "
                 "and death cancellation\n";
}
