#pragma once
#include "vco/common.hpp"

namespace vco::game {
struct CharacterAppearance {
    int role, face, body;
};

// Keep the chosen face; repair incompatible rig/clothing using the client catalog.
CharacterAppearance character_appearance(const Json &character, const Json &creation);
bool normalize_character_appearance(Json &character, const Json &creation);
bool female_character(const Json &character);
} // namespace vco::game
