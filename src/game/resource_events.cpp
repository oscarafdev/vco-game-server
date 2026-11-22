#include "vco/game/resource_events.hpp"
#include "vco/game/data.hpp"
namespace vco::game {
void project_resource_events(Data &data, const std::function<void(const Json &, bool)> &publish,
                             std::chrono::steady_clock::time_point now) {
    data.resource_stock.refresh(data.resources.at("Nodes"), now);
    auto changes = std::move(data.resource_stock.changes);
    data.resource_stock.changes.clear();
    for (auto &[id, visible] : changes)
        for (auto &node : data.resources.at("Nodes"))
            if (node.at("Id") == id) {
                publish(node, visible);
                break;
            }
}
} // namespace vco::game
