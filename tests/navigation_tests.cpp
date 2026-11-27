#include "vco/game/navigation.hpp"
#include "vco/game/search_areas.hpp"
#include <cmath>
namespace {
void check(bool condition, const char *description) {
    if (!condition)
        throw std::runtime_error(description);
}
} // namespace
void navigation_tests() {
    using namespace vco;
    using namespace vco::game;
    auto surface = std::make_shared<Surface>(
        std::vector<Triangle>{{{0, 0, 0}, {3, 0, 0}, {3, 0, 3}}, {{0, 0, 0}, {3, 0, 3}, {0, 0, 3}}});
    auto file = std::filesystem::temp_directory_path() / ("vco-path-" + uuid() + ".path");
    auto write = [&](std::initializer_list<int> values) {
        protocol::Writer writer;
        for (auto value : values)
            writer.u32(value);
        std::ofstream stream(file, std::ios::binary);
        stream.write(reinterpret_cast<const char *>(writer.data.data()), writer.data.size());
    };
    write({3, 3, 4, -1, 4});
    auto grid = PathGrid::load(file, {0, 0, 3, 3, -1});
    check(grid.open(0, 0) && !grid.open(1, 1) && grid.open(2, 2), "PATH signed RLE");
    check(grid.center(0, 0) == Point{.5f, 2.5f}, "PATH inverted Z frame");
    check(grid.cell({.5f, 2.5f}) == std::pair{0, 0}, "Native PATH inverse frame returns the original cell");
    check(grid.cell({-.5f, -.5f}) == std::pair{0, 2} && !grid.cell({-1, 0}), "Native truncation fringe");
    check(!grid.cell({std::numeric_limits<float>::quiet_NaN(), 0}),
          "Nonfinite native PATH points fail closed");
    check(!grid.line(grid.center(0, 1), grid.center(2, 1)) && !grid.step(0, 0, 1, 1) &&
              !grid.step(0, 1, 1, 0),
          "Blocked cells and diagonal corner constraints");
    Navigation planner(surface, grid);
    auto from = grid.center(0, 1), to = grid.center(2, 1);
    auto route = planner.route(from, to, 0);
    check(surface->covers(from, to, 0.f) && route && route->size() > 1 && route->back() == to,
          "PATH must route around obstacles on a continuous GM floor");
    for (auto point : *route) {
        check(planner.covers(from, point, 0), "Smoothing must preserve every obstacle");
        from = point;
    }
    auto escape = planner.route(grid.center(1, 1), to, 0);
    check(escape && escape->size() == 1 && !planner.route(to, grid.center(1, 1), 0),
          "Blocked origin can escape; blocked destination stays rejected");
    auto same_cell = planner.route(grid.center(1, 1), {1.6f, 1.5f}, 0);
    check(same_cell && same_cell->size() == 1, "Native same-cell rule");
    Navigation suppressed(surface, grid, {{-1, -1, 4, 4}});
    auto suppressed_route = suppressed.route(grid.center(0, 1), to, 0);
    check(suppressed_route && suppressed_route->size() == 1, "Disabled A* area is not a wall");
    write({2, 2, 1, -1, 2});
    grid = PathGrid::load(file, {0, 0, 2, 2, -1});
    check(grid.line(grid.center(0, 0), grid.center(1, 1)) &&
              grid.line(grid.center(1, 1), grid.center(0, 0)) && !grid.step(0, 0, 1, 1),
          "Native column sweep differs from A* at exact corners");
    write({2, 2, 2, -1, 1});
    grid = PathGrid::load(file, {0, 0, 2, 2, -1});
    check(!grid.line(grid.center(0, 0), grid.center(1, 1)),
          "Native oblique sweep includes the other side of a corner");
    for (auto values : {std::vector<int>{0, 2, 4}, std::vector<int>{2, 2, 3}, std::vector<int>{2, 2, 5},
                        std::vector<int>{2, 2, 0}, std::vector<int>{2, 2, -2147483647 - 1},
                        std::vector<int>{4097, 1, 4097}, std::vector<int>{-1, 1, 1}}) {
        protocol::Writer writer;
        for (auto value : values)
            writer.u32(value);
        {
            std::ofstream stream(file, std::ios::binary);
            stream.write(reinterpret_cast<const char *>(writer.data.data()), writer.data.size());
        }
        bool rejected = false;
        try {
            PathGrid::load(file, {0, 0, 3, 3, -1});
        } catch (const std::runtime_error &) {
            rejected = true;
        }
        check(rejected, "Malformed PATH must fail closed");
    }
    {
        std::ofstream input(file);
        input << "[1003002]\nArea0=-55,-90,-30,-79\n";
    }
    auto areas = load_search_areas(file, 1003002);
    check(areas.size() == 1 && areas[0].contains({-40, -85}) && !areas[0].contains({-55, -85}) &&
              load_search_areas(file, 1024001).empty(),
          "Original DisableArea selects only its scene and uses strict rectangle endpoints");
    for (const std::string value : {"1,2,3", "1,2,3,4,5", "1,2,NaN,4", "1,2,3,Infinity", "1,2,3,4junk"}) {
        {
            std::ofstream output(file);
            output << "[1003002]\nArea0=" << value;
        }
        bool rejected = false;
        try {
            load_search_areas(file, 1003002);
        } catch (const std::exception &) {
            rejected = true;
        }
        check(rejected, "Malformed or nonfinite original search-area fields must fail closed");
    }
    {
        std::ofstream output(file);
        output << "\xef\xbb\xbf[1003002]\n aReA0=+1, 2, 3, 4 ; original comment\n";
    }
    areas = load_search_areas(file, 1003002);
    check(areas.size() == 1 && areas[0].contains({2, 3}),
          "Native search-area INI preserves BOM, case, sign and comment handling");
    std::filesystem::remove(file);
    Surface disconnected({{{0, 0, 0}, {2, 0, 0}, {0, 0, 2}}, {{0, 10, 0}, {2, 10, 0}, {2, 10, 2}}});
    check(!disconnected.covers({.2f, .2f}, {1.8f, 1.8f}, 0.f),
          "Overlapping projections cannot jump between disconnected floors");
    if (auto root = std::getenv("VCO_RESOURCE_PATH")) {
        auto original = Navigation::load(root, 1024001, false);
        check(bool(original), "Original Athens GM and PATH must load on Linux");
        Point at{15.4f, 6.9f}, target{50.91483f, -64.596214f};
        auto native_route = original->route(at, target, 23.16f);
        check(native_route && native_route->size() > 1 && native_route->back() == target,
              "Original Athens reachable route");
        for (auto point : *native_route) {
            check(original->covers(at, point, 23.16f), "Original surface and PATH constrain every segment");
            at = point;
        }
        check(!original->route(at, {43.036316f, -60.39434f}, 23.16f), "Original building obstacle");
        auto church = original->to_range(at, {20.5f, -70}, 23.16f, 2.5f);
        check(church && !church->empty() &&
                  std::hypot(church->back().x - 20.5f, church->back().z + 70) <= 2.5f,
              "Original gate interaction radius remains reachable");
        std::cout << "PASS original Athens GM/PATH: route, height, building rejection and gate radius\n";
    }
    std::cout << "PASS navigation: signed RLE, native frame and fringe, corners, malformed files, search "
                 "areas, connected floors and surface-constrained routes\n";
}
