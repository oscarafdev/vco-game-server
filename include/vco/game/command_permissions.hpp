#pragma once
#include "vco/common.hpp"
#include <string_view>
#include <unordered_set>
namespace vco::game {
class CommandPermissions {
    bool development_mode_ = false;
    std::unordered_set<std::string> administrators_;

  public:
    explicit CommandPermissions(const Json &settings);
    static bool privileged(std::string_view command);
    bool allows(const std::string &account) const;
};
} // namespace vco::game
