#pragma once
#include "vco/common.hpp"
namespace vco::game {
Json native_dialogue_text(const std::string &key);
Json native_dialogue_option(int command, const std::string &key);
void validate_dialogue_resources(const Json &npcs, const std::filesystem::path &resource);
} // namespace vco::game
