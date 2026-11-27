#include "vco/game/navigation.hpp"
#include <algorithm>
#include <cmath>
#include <limits>

namespace vco::game {
namespace {
std::optional<std::pair<int, int>> interval(double low, double high, double origin, double extent,
                                            int count) {
    const auto spacing = extent / count;
    const auto rounding = 4 * std::numeric_limits<float>::epsilon() * (std::abs(origin) + extent);
    // Conservatively include neighbouring cells to retain float-center rounding
    // at borders; the exact native circle check below determines membership.
    const auto first = std::floor((low - origin - rounding) / spacing) - 1;
    const auto last = std::ceil((high - origin + rounding) / spacing) + 1;
    if (last < 0 || first >= count)
        return {};
    return std::pair{static_cast<int>(std::clamp(first, 0.0, double(count - 1))),
                     static_cast<int>(std::clamp(last, 0.0, double(count - 1)))};
}
} // namespace

std::vector<Point> PathGrid::centers_in_radius(Point at, float radius) const {
    std::vector<Point> points;
    if (!std::isfinite(at.x) || !std::isfinite(at.z) || !std::isfinite(radius) || radius <= 0 ||
        columns <= 0 || rows <= 0)
        return points;
    const auto horizontal =
        interval(double(at.x) - radius, double(at.x) + radius, frame_.x, frame_.width, columns);
    const auto vertical =
        interval(double(at.z) - radius, double(at.z) + radius, frame_.z, frame_.height, rows);
    if (!horizontal || !vertical)
        return points;
    for (int row = rows - 1 - vertical->second; row <= rows - 1 - vertical->first; ++row)
        for (int column = horizontal->first; column <= horizontal->second; ++column) {
            const auto candidate = center(column, row);
            const auto dx = candidate.x - at.x, dz = candidate.z - at.z;
            if (open(column, row) && std::isfinite(dx) && std::isfinite(dz) &&
                (std::isfinite(radius * radius)
                     ? dx * dx + dz * dz <= radius * radius
                     : double(dx) * dx + double(dz) * dz <= double(radius) * radius))
                points.push_back(candidate);
        }
    return points;
}
} // namespace vco::game
