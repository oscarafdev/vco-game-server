#pragma once
#include "vco/common.hpp"
#include <array>
#include <string_view>
namespace vco::game {
inline int prologue_hint(const Json &progress) {
    if (progress.is_null())
        return 0;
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
    return 0;
}
} // namespace vco::game
