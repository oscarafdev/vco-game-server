#pragma once
#include "vco/game/navigation.hpp"
#include <span>
namespace vco::game {
// Original beta payload: '#', count, little-endian X/Z pairs, optional final NUL.
std::optional<std::vector<Point>> read_native_movement(std::span<const std::uint8_t> payload);
} // namespace vco::game
