#pragma once
#include "vco/common.hpp"
#include <array>
#include <optional>
#include <string_view>
namespace vco::game {
inline std::optional<int> prologue_guide_page(const Json &progress) {
    if (progress.is_null())
        return {};
    auto step = progress.value("Step", std::string{});
    static constexpr std::array<std::pair<std::string_view, int>, 10> hints{{{"Captain", 0},
                                                                             {"Ship", 1},
                                                                             {"Crew", 2},
                                                                             {"Provisions", 3},
                                                                             {"ReturnToCaptain", 5},
                                                                             {"Armament", 6},
                                                                             {"Orders", 7},
                                                                             {"Departure", 8},
                                                                             {"Battle", 10},
                                                                             {"HighSeas", 11}}};
    for (auto [name, hint] : hints)
        if (step == name)
            return hint;
    return {};
}
inline int prologue_hint(const Json &progress) {
    return prologue_guide_page(progress).value_or(0);
}
} // namespace vco::game
