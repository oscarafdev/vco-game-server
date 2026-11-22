#pragma once
#include "vco/game/data.hpp"
namespace vco::game {
// Persistent wear belongs to a physical piece; limits belong to the shared catalog.
inline int equipment_maximum(const Data &data, const Json &item) {
    auto name = item.value("Name", std::string{});
    return data.catalog.contains(name) ? data.catalog[name].value("DFGMax", 0) : 0;
}
inline int equipment_durability(const Data &data, const Json &item) {
    int maximum = equipment_maximum(data, item);
    int loss = item.contains("WearLoss") && !item["WearLoss"].is_null() ? item["WearLoss"].get<int>() : 0;
    return maximum <= 0 ? 0 : maximum - std::clamp(loss, 0, maximum);
}
} // namespace vco::game
