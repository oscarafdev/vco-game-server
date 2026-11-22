#include "vco/game/native_movement.hpp"
#include <cmath>
namespace vco::game {
std::optional<std::vector<Point>> read_native_movement(std::span<const std::uint8_t> payload) {
    if (payload.size() < 2 || payload[0] != '#' || payload[1] < 1 || payload[1] > 31)
        return std::nullopt;
    std::size_t count = payload[1], size = 2 + count * 8;
    if (payload.size() != size && !(payload.size() == size + 1 && payload[size] == 0))
        return std::nullopt;
    protocol::Reader reader(payload);
    reader.seek(2);
    std::vector<Point> points;
    points.reserve(count);
    for (std::size_t i = 0; i < count; ++i) {
        float x = reader.f32(), z = reader.f32();
        if (!std::isfinite(x) || !std::isfinite(z))
            return std::nullopt;
        points.push_back({x, z});
    }
    return points;
}
} // namespace vco::game
