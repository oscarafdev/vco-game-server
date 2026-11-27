#include "file_fixture.hpp"
#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/navigation.hpp"
#include "vco/game/player.hpp"
#include <cmath>

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
void original_movement(vco::game::Data &data, int scene) {
    using namespace vco;
    using namespace vco::game;
    const auto navigation = data.navigation(scene);
    const auto spawn = navigation->spawn();
    const auto &info = data.scene(scene);
    check(spawn && !info.sea && info.path_frame,
          "Original BBO land scene supplies its native coordinate frame");
    const auto grid = PathGrid::load(resolve_case(data.config.at("ResourcePath").get<std::string>(),
                                                  "Path/" + std::to_string(scene) + ".path"),
                                     *info.path_frame);
    std::optional<Point> start, destination;
    std::optional<float> floor;
    // Derive fixture endpoints from original cells and mesh; no synthetic
    // spawn or assumed beta coordinates are introduced into BBO resources.
    for (const auto point : grid.centers_in_radius({spawn->x, spawn->z}, 20)) {
        const auto height = navigation->height(point);
        if (!height)
            continue;
        if (!start) {
            start = point;
            floor = height;
        } else if (point != *start && navigation->covers(*start, point, *floor)) {
            destination = point;
            break;
        }
    }
    check(start && destination, "Original BBO walk mesh and PATH contain connected fixture endpoints");
    auto record = data.character_defaults;
    record["Name"] = "BboMovementFixture";
    record["Scene"] = scene;
    record["Position"] = {start->x, *floor, start->z};
    record["Prologue"] = {{"Step", "Completed"}};
    Player player(data, "bbo-movement");
    player.document = {{"Characters", Json::array({record})}};
    player.begin();
    player.handle(protocol::Writer(0x0b).u8('#').u8(1).f32(destination->x).f32(destination->z).u8(0).data);
    player.motion.started -= std::chrono::hours(1);
    player.tick_movement();
    check(player.motion.now().x == destination->x && player.motion.now().z == destination->z,
          "BBO world actor accepts the native movement packet on original large-grid terrain");
    player.checkpoint();
    const auto saved = player.character().at("Position");
    Player restored(data, "bbo-movement-reconnected");
    restored.document = restart_database(player.document);
    restored.begin();
    check(restored.scene == scene && restored.motion.now().x == saved[0].get<float>() &&
              restored.motion.now().z == saved[2].get<float>(),
          "BBO authoritative position survives SQLite close/reopen on the same native map");
}
} // namespace

void bbo_navigation_tests() {
    using namespace vco;
    using namespace vco::game;
    TemporaryFile file(".path");
    file.write(
        protocol::Writer().u32(256).u32(512).u32(321).u32(std::uint32_t(-1)).u32(256 * 512 - 322).data);
    for (const auto frame : {MapFrame{-100, -300, 512, 1024}, MapFrame{1000000, -1000000, .125f, .125f}}) {
        const auto grid = PathGrid::load(file.path, frame);
        for (const auto at :
             {grid.center(0, 0), grid.center(255, 511), grid.center(35, 37), Point{frame.x - 1, frame.z - 1}})
            for (const auto radius : {.001f, 1.f, 2.5f, 7.f}) {
                std::vector<Point> expected;
                for (int row = 0; row < grid.rows; ++row)
                    for (int column = 0; column < grid.columns; ++column) {
                        const auto point = grid.center(column, row);
                        const auto dx = point.x - at.x, dz = point.z - at.z;
                        if (grid.open(column, row) && dx * dx + dz * dz <= radius * radius)
                            expected.push_back(point);
                    }
                check(grid.centers_in_radius(at, radius) == expected,
                      "Spatial radius query preserves exhaustive native membership and stable row order");
            }
    }
    file.write(protocol::Writer().u32(4096).u32(4096).u32(4096 * 4096).data);
    {
        const auto grid = PathGrid::load(file.path, {0, 0, 4096, 4096});
        check(grid.open(4095, 4095) && grid.cell(grid.center(4000, 3000)) == std::pair{4000, 3000},
              "Largest original BBO dimensions retain exact cell/frame mapping");
        check(grid.centers_in_radius({2048.5f, 2048.5f}, .01f) == std::vector<Point>{{2048.5f, 2048.5f}},
              "Local interaction on a sixteen-million-cell map only visits the spatial neighbourhood");
        check(grid.centers_in_radius({-10, -10}, 1).empty() &&
                  grid.centers_in_radius({0, 0}, std::numeric_limits<float>::infinity()).empty(),
              "Outside-map and invalid radius requests fail closed");
    }
    auto surface = std::make_shared<Surface>(std::vector<Triangle>{{{0, 0, 0}, {256, 0, 0}, {256, 0, 256}},
                                                                   {{0, 0, 0}, {256, 0, 256}, {0, 0, 256}}});
    file.write(protocol::Writer()
                   .u32(256)
                   .u32(256)
                   .u32(127 * 256 + 10)
                   .u32(std::uint32_t(-230))
                   .u32(256 * 256 - 127 * 256 - 240)
                   .data);
    const auto grid = PathGrid::load(file.path, {0, 0, 256, 256});
    Navigation navigation(surface, grid);
    const auto from = grid.center(9, 126), to = grid.center(12, 128);
    const auto route = navigation.route(from, to, 0);
    check(route && route->size() > 1 && route->back() == to,
          "BBO-sized A* routes around original blocked cells instead of crossing the barrier");
    auto previous = from;
    for (const auto point : *route) {
        check(navigation.covers(previous, point, 0), "Every smoothed large-grid segment stays navigable");
        previous = point;
    }
    if (const auto root = std::getenv("VCO_BBO_RESOURCE_PATH")) {
        std::size_t supported = 0, other_encoding = 0;
        const auto paths = resolve_case(root, "Path");
        for (const auto &entry : std::filesystem::directory_iterator(paths)) {
            if (entry.path().extension() != ".path")
                continue;
            const bool ocean = entry.path().stem() == "1000001" || entry.path().stem() == "1000003";
            std::optional<PathGrid> loaded;
            try {
                loaded = PathGrid::load(entry.path(), {0, 0, 4096, 4096});
            } catch (const std::runtime_error &) {
                if (!ocean)
                    throw;
            }
            if (ocean) {
                check(!loaded, "Unknown high-seas representation must not be decoded as signed RLE");
                ++other_encoding;
            } else {
                check(loaded && loaded->columns > 0 && loaded->rows > 0, "Original grid decodes completely");
                ++supported;
            }
        }
        check(supported > 0 && other_encoding == 2, "Original BBO PATH inventory boundary is explicit");
        auto config = game_fixture_settings();
        config["ClientProtocol"] = "bbo";
        config["ResourcePath"] = root;
        Data data(config);
        check(data.navigation(1024001) && data.navigation(1024002),
              "Original BBO Athens city and port load both walk mesh and native-size obstacles");
        original_movement(data, 1024001);
        original_movement(data, 1024002);
        std::cout << "PASS " << supported << " original BBO signed-RLE grids; " << other_encoding
                  << " high-seas encodings left unsupported\n";
    }
    std::cout << "PASS BBO grid dimensions, spatial queries, float-border parity and obstacle routing\n";
}
