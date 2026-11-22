#pragma once
#include "vco/common.hpp"
#include <chrono>
#include <map>
namespace vco::game {
class ResourceStock {
    using Time = std::chrono::steady_clock::time_point;
    struct State {
        int remaining;
        Time ready;
    };
    std::map<std::string, State> nodes_;

  public:
    int remaining(const Json &node, Time now);
    std::vector<std::pair<std::string, bool>> changes;
    bool available(const Json &node, Time now) {
        return remaining(node, now) > 0;
    }
    bool consume(const Json &node, Time now);
    void refresh(const Json &nodes, Time now);
};
} // namespace vco::game
