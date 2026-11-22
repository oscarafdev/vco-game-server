#pragma once
#include <cstdint>
#include <map>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>
namespace vco::runtime {
// Scene membership is the original protocol's visibility boundary; no new visibility radius is imposed.
class SceneIndex {
    std::map<std::string, int> owners_;
    std::map<int, std::set<std::string>> scenes_;

  public:
    void upsert(const std::string &key, int scene);
    void erase(const std::string &key);
    const std::set<std::string> &members(int scene) const;
    void clear() {
        owners_.clear();
        scenes_.clear();
    }
};
struct SpatialPosition {
    int scene;
    float x, z;
};
// Broad phase only. Callers apply their existing exact range checks to the same position snapshot.
class SpatialIndex {
    using Cell = std::tuple<int, std::int64_t, std::int64_t>;
    double cell_size_;
    SceneIndex scenes_;
    std::map<std::string, SpatialPosition> positions_;
    std::map<std::string, Cell> membership_;
    std::map<Cell, std::set<std::string>> cells_;
    std::map<int, std::set<std::string>> overflow_;
    std::optional<std::int64_t> coordinate(double value) const;

  public:
    explicit SpatialIndex(double cell_size);
    void upsert(const std::string &key, SpatialPosition position);
    void erase(const std::string &key);
    std::vector<std::string> candidates(int scene, float x, float z, float radius) const;
    const SpatialPosition &position(const std::string &key) const {
        return positions_.at(key);
    }
};
} // namespace vco::runtime
