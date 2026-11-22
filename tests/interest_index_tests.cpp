#include "game_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include "vco/runtime/interest_index.hpp"
#include <cmath>
#include <limits>
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void interest_index_tests() {
    using namespace vco;
    using namespace vco::runtime;
    SceneIndex scenes;
    scenes.upsert("z", 1);
    scenes.upsert("a", 1);
    scenes.upsert("a", 1);
    check(scenes.members(1) == std::set<std::string>{"a", "z"}, "Scene relevance is ordered and idempotent");
    scenes.upsert("a", 2);
    scenes.erase("z");
    scenes.erase("z");
    check(scenes.members(1).empty() && scenes.members(2) == std::set<std::string>{"a"},
          "Moving/leaving removes old scene membership without duplicate delivery");
    SpatialIndex spatial(8);
    std::map<std::string, SpatialPosition> points;
    for (int i = 0; i < 10000; ++i) {
        auto key = "player-" + std::to_string(i);
        SpatialPosition point{i % 7, float((i * 37) % 1000) - 500, float((i * 61) % 1000) - 500};
        points[key] = point;
        spatial.upsert(key, point);
    }
    for (int i = 0; i < 100; ++i) {
        float x = float((i * 43) % 1000) - 500, z = float((i * 79) % 1000) - 500, radius = float(i % 80);
        int scene = i % 7;
        auto result = spatial.candidates(scene, x, z, radius);
        check(std::is_sorted(result.begin(), result.end()) &&
                  std::adjacent_find(result.begin(), result.end()) == result.end(),
              "Spatial broad phase retains original SID tie order and never duplicates a candidate");
        for (auto &[key, point] : points)
            if (point.scene == scene && std::hypot(point.x - x, point.z - z) <= radius)
                check(std::binary_search(result.begin(), result.end(), key),
                      "Indexed AI query must include every original full-scan range match");
        for (auto &key : result)
            check(points.at(key).scene == scene, "Spatial candidates never cross original scene boundaries");
    }
    spatial.upsert("moved", {1, -.01f, -.01f});
    spatial.upsert("moved", {2, 900, 900});
    auto old = spatial.candidates(1, 0, 0, 1);
    check(!std::binary_search(old.begin(), old.end(), "moved"),
          "Cross-cell and cross-scene moves remove obsolete grid membership");
    spatial.upsert("extreme", {1, std::numeric_limits<float>::max(), 0});
    auto extreme = spatial.candidates(1, std::numeric_limits<float>::max(), 0, 1);
    check(std::find(extreme.begin(), extreme.end(), "extreme") != extreme.end(),
          "Extreme finite coordinates use a bounded occupied-cell fallback without integer overflow or huge "
          "empty-grid loops");
    spatial.erase("extreme");
    spatial.erase("extreme");
    bool refused = false;
    try {
        spatial.candidates(1, 0, 0, -1);
    } catch (const std::invalid_argument &) {
        refused = true;
    }
    check(refused, "Invalid spatial radii cannot enter simulation queries");
    game::Data data(game_fixture_settings());
    auto make = [&](std::string sid, int object, int scene) {
        auto p = std::make_shared<game::Player>(data, sid);
        auto record = data.character_defaults;
        record["Name"] = sid;
        record["Scene"] = scene;
        record["Prologue"] = {{"Step", "Completed"}};
        p->document = {{"Characters", Json::array({record})}};
        p->object = object;
        p->begin();
        data.world->join(p);
        return p;
    };
    auto a = make("index-a", 5001, 1024002), b = make("index-b", 5002, 1024002),
         c = make("index-c", 5003, 1032002);
    b->motion = {1000, 1000, 1000, 1000, 4};
    a->output.clear();
    b->output.clear();
    c->output.clear();
    auto marker = protocol::system_message("scene relevance fixture");
    data.world->emit(1024002, marker);
    check(a->output == std::vector<Bytes>{marker} && b->output == std::vector<Bytes>{marker} &&
              c->output.empty(),
          "Index keeps original scene-wide visibility, including far players, without inventing a land/naval "
          "view cutoff");
    a->output.clear();
    b->output.clear();
    c->output.clear();
    b->travel(1032002, {86.85f, 4.15f, 95.28f});
    check(
        data.world->players(1024002) == std::vector<std::shared_ptr<game::Player>>{a} &&
            data.world->players(1032002) == std::vector<std::shared_ptr<game::Player>>{b, c},
        "Original scene travel updates relevance index before destination presence and retains SID ordering");
    a->output.clear();
    b->output.clear();
    c->output.clear();
    data.world->emit(1032002, marker);
    check(a->output.empty() && b->output == std::vector<Bytes>{marker} &&
              c->output == std::vector<Bytes>{marker},
          "Travel cannot retain old-scene delivery or omit new-scene delivery");
    data.world->leave(b->session);
    b->output.clear();
    data.world->emit(1032002, marker);
    check(b->output.empty() && data.world->players(1032002) == std::vector<std::shared_ptr<game::Player>>{c},
          "Retired actor cannot receive scene broadcasts through an obsolete index entry");
    std::cout
        << "PASS scene relevance and spatial broad phase: original far visibility, travel/retire membership, "
           "deterministic ties, 10000-entity full-scan oracle and extreme-coordinate safety\n";
}
