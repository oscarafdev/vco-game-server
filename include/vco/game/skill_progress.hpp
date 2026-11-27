#pragma once
#include "vco/common.hpp"
#include <algorithm>

namespace vco::game {
inline bool skill_promoted(const Json &character, const std::string &key) {
    const auto &advanced = character.at("AdvancedSkills");
    return std::find(advanced.begin(), advanced.end(), key) != advanced.end();
}

inline int skill_level_cap(const Json &rules, bool promoted) {
    return rules.value(promoted ? "PhaseTwoCap" : "PhaseOneCap", promoted ? 100 : 31);
}
} // namespace vco::game
