#include "file_fixture.hpp"
#include "game_fixture.hpp"
#include "native_mesh_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/player.hpp"
#include <cmath>
#include <limits>
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void walk_mesh_tests() {
    using namespace vco;
    using namespace vco::game;
    TemporaryFile file(".GM");
    auto original = native_walk_mesh({{0, 1, 0, 3, 0}, {0, 1, 1, 3, 3}, {1, 1, 2, 3, 0}},
                                     {{{0, 1, 2}}, {{0, 1, 2}}, {{0, 1, 2}}},
                                     {{{0, 0, 0}, {2, 2, 0}, {0, 0, 2}, {0, 10, 0}, {1, 10, 0}, {0, 10, 1}},
                                      {{10, 20, 0}, {12, 20, 0}, {10, 20, 2}}});
    file.write(original);
    auto surface = Surface::load(file.path);
    check(surface && surface->height({1.5f, .1f}) == 1.5f && surface->height({.5f, .5f}) == 10,
          "Original native slopes interpolate and overlapping floors use downward-ray first surface");
    check(surface->height({10.5f, .5f}) == 20, "Objects in another native vertex buffer use its own base");
    auto nan = std::numeric_limits<float>::quiet_NaN();
    check(!surface->height({5, 5}) && !surface->height({nan, 0}),
          "Missing or nonfinite points cannot acquire arbitrary nearby height");
    auto center = surface->nearest_center({0, 0}, 1);
    check(center && center->x > 10 && !surface->nearest_center({nan, 0}, 1) &&
              !surface->nearest_center({0, 0}, -1),
          "Arrival centers respect original marker exclusion radius and reject invalid inputs");
    auto reject = [&](Bytes bytes) {
        file.write(bytes);
        bool failed = false;
        try {
            Surface::load(file.path);
        } catch (const std::exception &) {
            failed = true;
        }
        check(failed, "Malformed native GM must be rejected without a partial mesh");
    };
    auto bad = original;
    bad.pop_back();
    reject(bad);
    bad = original;
    fixture_bytes(bad, 32, protocol::Writer().u32(0xffffffff).data);
    reject(bad);
    bad = original;
    fixture_bytes(bad, 72 + 3 * 104, protocol::Writer().u16(3).data);
    reject(bad);
    if (std::getenv("VCO_RESOURCE_PATH")) {
        Data data(game_fixture_settings());
        auto record = data.character_defaults;
        record["Name"] = "WalkHeightFixture";
        record["Scene"] = 1032002;
        record["Position"] = {86.85f, 4.15f, 95.28f};
        record["Money"] = 200;
        record["Prologue"] = {{"Step", "Completed"}};
        Player p(data, "walk-height");
        p.document = {{"Characters", Json::array({record})}};
        p.begin();
        check(std::abs(p.height - 11.927696f) < .001f,
              "Reconnect chooses original upper-port surface rather than stale dock height");
        p.travel(1032002, {86.85f, 4.15f, 95.28f});
        check(p.character().at("Scene") == 1032002 &&
                  p.character().at("Position") == Json::array({86.85f, 11.93f, 95.28f}),
              "Destination checkpoint stores original corrected surface height and coordinates");
        Player reconnect(data, "walk-reconnect");
        reconnect.document = restart_database(p.document);
        reconnect.begin();
        check(std::abs(reconnect.height - 11.927696f) < .001f && reconnect.character().at("Money") == 200,
              "Real SQLite reload preserves native surface height and existing progress");
    }
    std::cout << "PASS original native GM slopes, object/buffer offsets, overlapping floors, malformed "
                 "meshes and upper-port reconnect height\n";
}
