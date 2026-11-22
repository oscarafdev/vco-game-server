#include "vco/runtime/interest_index.hpp"
#include <cmath>
#include <limits>
#include <stdexcept>
namespace vco::runtime {
void SceneIndex::upsert(const std::string &key, int scene) {
    auto old = owners_.find(key);
    if (old != owners_.end() && old->second == scene)
        return;
    erase(key);
    scenes_[scene].insert(key);
    owners_[key] = scene;
}
void SceneIndex::erase(const std::string &key) {
    auto old = owners_.find(key);
    if (old == owners_.end())
        return;
    auto scene = scenes_.find(old->second);
    if (scene != scenes_.end()) {
        scene->second.erase(key);
        if (scene->second.empty())
            scenes_.erase(scene);
    }
    owners_.erase(old);
}
const std::set<std::string> &SceneIndex::members(int scene) const {
    static const std::set<std::string> empty;
    auto found = scenes_.find(scene);
    return found == scenes_.end() ? empty : found->second;
}
SpatialIndex::SpatialIndex(double size) : cell_size_(size) {
    if (!std::isfinite(size) || size <= 0)
        throw std::invalid_argument("Spatial cells require a finite positive size");
}
std::optional<std::int64_t> SpatialIndex::coordinate(double value) const {
    auto cell = std::floor(value / cell_size_);
    // Use an exclusive upper bound: double cannot represent INT64_MAX exactly.
    constexpr double limit = 9223372036854775808.0;
    if (!std::isfinite(cell) || cell < -limit || cell >= limit)
        return {};
    return static_cast<std::int64_t>(cell);
}
void SpatialIndex::erase(const std::string &key) {
    auto found = positions_.find(key);
    if (found == positions_.end())
        return;
    auto cell = membership_.find(key);
    if (cell != membership_.end()) {
        auto bucket = cells_.find(cell->second);
        bucket->second.erase(key);
        if (bucket->second.empty())
            cells_.erase(bucket);
        membership_.erase(cell);
    } else {
        auto bucket = overflow_.find(found->second.scene);
        bucket->second.erase(key);
        if (bucket->second.empty())
            overflow_.erase(bucket);
    }
    scenes_.erase(key);
    positions_.erase(found);
}
void SpatialIndex::upsert(const std::string &key, SpatialPosition at) {
    if (!std::isfinite(at.x) || !std::isfinite(at.z))
        throw std::invalid_argument("Spatial position must be finite");
    erase(key);
    positions_[key] = at;
    scenes_.upsert(key, at.scene);
    auto x = coordinate(at.x), z = coordinate(at.z);
    if (!x || !z) {
        overflow_[at.scene].insert(key);
        return;
    }
    Cell cell{at.scene, *x, *z};
    membership_[key] = cell;
    cells_[cell].insert(key);
}
std::vector<std::string> SpatialIndex::candidates(int scene, float x, float z, float radius) const {
    if (!std::isfinite(x) || !std::isfinite(z) || !std::isfinite(radius) || radius < 0)
        throw std::invalid_argument("Spatial query requires a finite centre and nonnegative radius");
    auto lo_x = coordinate(double(x) - radius), hi_x = coordinate(double(x) + radius),
         lo_z = coordinate(double(z) - radius), hi_z = coordinate(double(z) + radius);
    if (!lo_x || !hi_x || !lo_z || !hi_z) {
        const auto &all = scenes_.members(scene);
        return {all.begin(), all.end()};
    }
    std::set<std::string> result;
    auto overflow = overflow_.find(scene);
    if (overflow != overflow_.end())
        result = overflow->second;
    auto it = cells_.lower_bound({scene, *lo_x, std::numeric_limits<std::int64_t>::min()});
    // Visit occupied cells only, even for extreme queries spanning billions of empty cells.
    for (; it != cells_.end() && std::get<0>(it->first) == scene && std::get<1>(it->first) <= *hi_x; ++it)
        if (std::get<2>(it->first) >= *lo_z && std::get<2>(it->first) <= *hi_z)
            result.insert(it->second.begin(), it->second.end());
    return {result.begin(), result.end()};
}
} // namespace vco::runtime
