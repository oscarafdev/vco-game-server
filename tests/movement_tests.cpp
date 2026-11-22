#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/native_movement.hpp"
#include "vco/game/player.hpp"
#include <cmath>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void movement_tests() {
    using namespace vco;
    using namespace vco::game;
    Motion rounding{22.68f, -24.67f, 22.68f, -24.67f, 100000};
    rounding.move_to(.04f, -46.06f);
    rounding.started -= std::chrono::seconds(1);
    check(rounding.now().x == .04f && rounding.now().z == -46.06f,
          "Arrival retains the exact native endpoint despite floating-point cancellation");
    auto payload = protocol::Writer().u8('#').u8(2).f32(16).f32(6).f32(17).f32(6).u8(0).data;
    auto points = read_native_movement(payload);
    check(points && *points == std::vector<Point>{{16, 6}, {17, 6}},
          "Native binary route preserves embedded zeroes and original point order without adding an origin");
    auto without_nul = payload;
    without_nul.pop_back();
    check(read_native_movement(without_nul) == points, "Original trailing NUL is optional");
    std::vector<Bytes> invalid{{'#'},   {'#', 32}, {'#', 0}, Bytes(payload.begin(), payload.end() - 2),
                               payload, payload,   payload};
    invalid[4].back() = 1;
    invalid[5].push_back(0);
    auto nan = protocol::Writer().f32(std::numeric_limits<float>::quiet_NaN()).data;
    std::copy(nan.begin(), nan.end(), invalid[6].begin() + 2);
    for (auto &bad : invalid)
        check(!read_native_movement(bad),
              "Truncated, oversized, nonfinite and malformed native routes fail closed");
    std::vector<Triangle> faces;
    for (int x = 0; x < 3; ++x)
        for (int z = 0; z < 3; ++z) {
            if (x == 1 && z == 1)
                continue;
            Vec3 a{float(x), 0, float(z)}, b{float(x + 1), 0, float(z)}, c{float(x + 1), 0, float(z + 1)},
                d{float(x), 0, float(z + 1)};
            faces.push_back({a, b, c});
            faces.push_back({a, c, d});
        }
    Surface surface(faces);
    Point from{.5f, 1.5f}, to{2.5f, 1.5f};
    check(!surface.covers(from, to, 0.f),
          "A reachable endpoint cannot authorize crossing a native floor hole");
    auto route = surface.route(from, to, 0);
    check(route && route->size() > 1 && route->back() == to,
          "Connected source triangles route around the missing floor");
    for (auto point : *route) {
        check(surface.covers(from, point, 0.f), "Every surface shortcut remains connected");
        from = point;
    }
    check(!surface.route({.5f, .5f}, {1.5f, 1.5f}, 0) &&
              !surface.route({std::numeric_limits<float>::quiet_NaN(), 0}, to, 0),
          "Missing and invalid destinations cannot snap to invented floor");
    Surface folded({{{0, 0, 0}, {2, 0, 0}, {0, 0, 2}}, {{2, 0, 0}, {0, 0, 2}, {-1, 10, -1}}});
    check(!folded.covers({.2f, .2f}, {-.5f, -.5f}, 0.f),
          "Overlapping floor projections cannot bypass the shared portal");
    auto folded_route = folded.route({.2f, .2f}, {-.5f, -.5f}, 0);
    check(folded_route && folded_route->size() > 1 && folded_route->back() == Point{-.5f, -.5f},
          "Folded floors remain reachable via their real shared edge");
    if (std::getenv("VCO_RESOURCE_PATH")) {
        Data data(game_fixture_settings());
        auto record = data.character_defaults;
        record["Name"] = "MovementFixture";
        record["Scene"] = 1024001;
        record["Position"] = {15.4f, 23.16f, 6.9f};
        record["Prologue"] = {{"Step", "Completed"}};
        Player player(data, "movement");
        player.document = {{"Characters", Json::array({record})}};
        player.begin();
        player.handle(protocol::Writer(0x0b).raw(payload).data);
        for (int i = 0; i < 6; ++i) {
            player.motion.started -= std::chrono::hours(1);
            player.tick_movement();
        }
        auto at = player.motion.now();
        check(at.x == 17 && at.z == 6 && player.route.empty(),
              "World ticks consume all native route legs rather than stopping at the first");
        for (auto &bad : invalid)
            player.handle(protocol::Writer(0x0b).raw(bad).data);
        check(player.motion.now().x == 17 && player.motion.now().z == 6,
              "Malformed native packets leave authoritative movement unchanged");
        player.command({"Stop", "5000", "5000"});
        check(player.motion.now().x == 17 && player.motion.now().z == 6,
              "Forged stop coordinates cannot teleport through obstacles");
        player.travel(player.scene, {17, player.height, 6});
        Player reloaded(data, "movement-reload");
        reloaded.document = restart_database(player.document);
        reloaded.begin();
        check(reloaded.scene == 1024001 && reloaded.motion.now().x == 17 && reloaded.motion.now().z == 6,
              "Reached native location survives SQLite close and reconnect");
    }
    std::cout << "PASS original movement binary routes, malformed packets, surface holes, folded floors, "
                 "safe shortcuts, queued arrival, stop authority and reconnect\n";
}
