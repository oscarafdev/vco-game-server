#include "vco/game/inventory_load.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/warehouse.hpp"
namespace vco::game {
namespace {
bool store_parcel(Data &data, Json &record, int view, Json item) {
    Items items(data, record);
    auto &bag = items.slots(view);
    if (view == 3)
        for (auto &stack : bag)
            if (Items::can_stack(stack, item)) {
                auto total = std::int64_t(stack.value("Amount", 1)) + item.value("Amount", 1);
                if (item.value("Amount", 1) <= 0 || total > 2147483647)
                    return false;
                stack["Amount"] = total;
                return true;
            }
    int slot = items.free_slot(view);
    if (!slot)
        return false;
    bag[std::to_string(slot)] = std::move(item);
    return true;
}
} // namespace
void Player::take_parcel(int slot, int destination) {
    if (leaving || properties.value("HP", 0) <= 0 || trading() || stall.open)
        return;
    auto &parcels = character()["Parcels"];
    if (slot < 1 || slot > std::min(data.mail_rules["ParcelSlots"].get<int>(), int(parcels.size())))
        return;
    auto parcel = parcels[slot - 1];
    auto before = character();
    if (destination == 1) {
        int view = parcel.value("View", 3);
        if (view != 1 && view != 2 && view != 3)
            view = 3;
        auto candidate = character();
        if (!store_parcel(data, candidate, view, parcel["Item"]) ||
            !inventory_load(data, candidate)
                 .fits(inventory_load(data, character()), properties.value("LoadMax", 100.f),
                       ship_max("Load"))) {
            send(protocol::system_message(
                data.text("item.noCapacity", "Your bag has no free space or carrying capacity.")));
            return;
        }
        if (!store_parcel(data, character(), view, parcel["Item"]))
            throw std::runtime_error("Validated parcel capacity disappeared");
    } else if (destination == 2) {
        if (!Warehouse(data, character()).store(parcel["Item"])) {
            send(protocol::system_message(data.text("warehouse.full", "Your warehouse is full.")));
            return;
        }
        warehouse_projection();
        warehouse_load();
    } else if (destination == 3) {
        send(protocol::system_message(data.text(
            "mail.parcelDestination", "Parcels can only be taken into your bag or your warehouse here.")));
        return;
    } else if (destination != 0) {
        send(protocol::system_message(
            data.text("item.invalidTarget", "That item cannot be used on this target.")));
        return;
    }
    parcels.erase(parcels.begin() + slot - 1);
    sync_inventory(before);
    send_parcels();
    dirty = true;
}
} // namespace vco::game
