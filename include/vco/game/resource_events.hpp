#pragma once
#include "vco/common.hpp"
#include <chrono>
#include <functional>
namespace vco::game {
class Data;
// A zone supplies its observers, including actors still awaiting their initial save.
void project_resource_events(Data &data, const std::function<void(const Json &, bool)> &publish,
                             std::chrono::steady_clock::time_point now);
} // namespace vco::game
