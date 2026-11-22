#pragma once
#include "vco/common.hpp"
namespace vco::game {
std::vector<int> shortcut_keys(const Json &shortcuts);
Json shortcut_rows(const Json &shortcuts);
} // namespace vco::game
