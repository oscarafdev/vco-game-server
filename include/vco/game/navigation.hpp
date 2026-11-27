#pragma once
#include "vco/game/data.hpp"
#include <map>
#include <unordered_map>
namespace vco::game {
struct Point {
    float x = 0, z = 0;
    auto operator<=>(const Point &) const = default;
};
struct Triangle {
    Vec3 a, b, c;
};
struct Portal {
    Point a, b;
    bool crossing(Point from, Point to, double &enter, double &exit) const;
};
class Surface {
    std::vector<Triangle> faces_;
    std::vector<Vec3> vertices_;
    std::vector<std::vector<std::pair<int, Portal>>> neighbours_;
    std::vector<Point> centers_;
    std::array<double, 3> barycentric(int face, Point at) const;
    int face_at(Point at, float height) const;
    bool covers(Point from, Point to, int face) const;

  public:
    explicit Surface(std::vector<Triangle> faces);
    std::optional<Vec3> spawn() const;
    std::optional<Vec3> nearest_center(Point at, float minimum_distance) const;
    static std::shared_ptr<Surface> load(const std::filesystem::path &path);
    std::optional<float> height(Point point) const;
    bool covers(Point from, Point to, float height) const;
    std::optional<std::vector<Point>> route(Point from, Point to, float height) const;
};
class PathGrid {
    MapFrame frame_;
    Bytes cells_;

  public:
    int columns = 0, rows = 0;
    static PathGrid load(const std::filesystem::path &path, MapFrame frame);
    std::optional<std::pair<int, int>> cell(Point at) const;
    Point center(int column, int row) const;
    bool open(int column, int row) const;
    bool step(int from_column, int from_row, int column, int row) const;
    bool line(Point from, Point to) const;
    std::vector<Point> centers_in_radius(Point at, float radius) const;
};
struct SearchArea {
    float left, bottom, right, top;
    bool contains(Point point) const;
};
class Navigation {
    std::shared_ptr<Surface> surface_;
    std::optional<PathGrid> grid_;
    std::vector<SearchArea> areas_;
    // Retain at most the directed neighbour count of an original 128x128 grid.
    // Larger BBO maps may recompute uncached edges; movement rules stay identical.
    static constexpr std::size_t maximum_cached_edges = 128 * 128 * 8;
    mutable std::unordered_map<std::uint64_t, bool> edges_;

  public:
    Navigation(std::shared_ptr<Surface> surface, std::optional<PathGrid> grid = {},
               std::vector<SearchArea> areas = {})
        : surface_(std::move(surface)), grid_(std::move(grid)), areas_(std::move(areas)) {}
    std::optional<float> height(Point point) const {
        return surface_->height(point);
    }
    std::optional<Vec3> spawn() const {
        return surface_->spawn();
    }
    std::optional<Vec3> nearest_center(Point at, float minimum_distance) const {
        return surface_->nearest_center(at, minimum_distance);
    }
    bool covers(Point from, Point to, float height) const;
    std::optional<std::vector<Point>> route(Point from, Point to, float height) const;
    std::optional<std::vector<Point>> to_range(Point from, Point to, float height, float radius) const;
    static std::shared_ptr<Navigation> load(const std::filesystem::path &resource, int scene, bool sea);
};
} // namespace vco::game
