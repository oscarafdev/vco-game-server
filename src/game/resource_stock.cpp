#include "vco/game/resource_stock.hpp"
namespace vco::game {
int ResourceStock::remaining(const Json &node, Time now) {
    std::string id = node["Id"];
    auto found = nodes_.find(id);
    if (found == nodes_.end())
        found = nodes_.emplace(id, State{node["Charges"], Time{}}).first;
    else if (found->second.remaining == 0 && now >= found->second.ready) {
        found->second = {node["Charges"], Time{}};
        changes.push_back({id, true});
    }
    return found->second.remaining;
}
bool ResourceStock::consume(const Json &node, Time now) {
    int count = remaining(node, now);
    if (count <= 0)
        return false;
    std::string id = node["Id"];
    nodes_[id] = {count - 1,
                  count == 1 ? now + std::chrono::seconds(node["RespawnSeconds"].get<int>()) : Time{}};
    if (count == 1)
        changes.push_back({id, false});
    return true;
}
void ResourceStock::refresh(const Json &nodes, Time now) {
    for (auto &node : nodes)
        remaining(node, now);
}
} // namespace vco::game
