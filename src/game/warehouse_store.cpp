#include "vco/game/items.hpp"
#include "vco/game/warehouse.hpp"
namespace vco::game {
int Warehouse::capacity() const {
    return data_.rules["Economy"]["WarehouseSlots"];
}
double Warehouse::load() const {
    double total = 0;
    for (auto &item : character_["Warehouse"])
        total +=
            double(data_.catalog.value(item["Name"].get<std::string>(), Json::object()).value("Weight", 0)) *
            item.value("Amount", 1);
    return total;
}
double Warehouse::maximum() const {
    return data_.rules["Economy"]["WarehouseLoad"].get<double>() + character_.value("WarehouseLoad", 0);
}
bool Warehouse::store(Json item, bool overflow) {
    int amount = item.value("Amount", 1);
    auto name = item.value("Name", std::string{});
    if (amount <= 0 || name.empty())
        return false;
    auto metadata = data_.catalog.value(name, Json::object());
    if (!overflow && load() + double(metadata.value("Weight", 0)) * amount > maximum())
        return false;
    auto &stored = character_["Warehouse"];
    if (metadata.value("ItemType", 0) != 10)
        for (auto &existing : stored)
            if (Items::can_stack(existing, item)) {
                auto total = std::int64_t(existing.value("Amount", 1)) + amount;
                if (total > 2147483647)
                    return false;
                existing["Amount"] = total;
                return true;
            }
    int last = overflow ? 2147483646 : capacity();
    for (int slot = 1; slot <= last; ++slot)
        if (!stored.contains(std::to_string(slot))) {
            stored[std::to_string(slot)] = std::move(item);
            return true;
        }
    return false;
}
int Warehouse::compact_inventory() {
    int overflow = 0;
    Items items(data_, character_);
    for (int view : {3, 1, 2, 4}) {
        auto &bag = items.slots(view);
        int capacity = Items::capacity(view);
        std::vector<int> invalid;
        for (auto item = bag.begin(); item != bag.end(); ++item) {
            int slot = std::stoi(item.key());
            if (slot < 1 || slot > capacity)
                invalid.push_back(slot);
        }
        std::sort(invalid.begin(), invalid.end());
        for (int slot : invalid) {
            auto item = bag[std::to_string(slot)];
            bag.erase(std::to_string(slot));
            int free = items.free_slot(view);
            if (free) {
                bag[std::to_string(free)] = item;
                continue;
            }
            free = view == 4 ? items.free_slot(1) : 0;
            if (free) {
                items.slots(1)[std::to_string(free)] = item;
                continue;
            }
            if (!store(item, true))
                throw std::runtime_error("Inventory overflow could not be preserved in warehouse");
            ++overflow;
        }
    }
    return overflow;
}
} // namespace vco::game
