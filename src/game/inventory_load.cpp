#include "vco/game/inventory_load.hpp"
namespace vco::game {
InventoryLoad inventory_load(const Data &data, const Json &character) {
    InventoryLoad result;
    for (int view : {1, 2, 3, 4, 8}) {
        auto &bag = view == 3 ? character["Items"] : character["Bags"][std::to_string(view)];
        for (auto &item : bag) {
            auto name = item["Name"].get<std::string>();
            auto metadata = data.catalog.value(name, Json::object());
            double weight = double(metadata.value("Weight", 0)) * item.value("Amount", 1);
            if (view == 8 || (view == 3 && (name == "IDName00004590" || metadata.value("ItemType", 1) == 14)))
                result.hold += weight;
            else
                result.personal += weight;
        }
    }
    return result;
}
} // namespace vco::game
