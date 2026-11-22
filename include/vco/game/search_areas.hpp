#pragma once
#include "vco/game/navigation.hpp"
namespace vco::game {
std::vector<SearchArea> load_search_areas(const std::filesystem::path &path, int scene);
} // namespace vco::game
