#include "vco/game/warehouse.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::warehouse_projection() {
    if (!warehouse_open)
        return;
    Json projected = Json::object();
    for (auto item = character()["Warehouse"].begin(); item != character()["Warehouse"].end(); ++item)
        projected[item.key()] = data.item_properties(item.value(), std::stoi(item.key()));
    for (auto &packet : warehouse_view.replace(data.packets, projected))
        send(std::move(packet));
}
void Player::warehouse_load() {
    Warehouse warehouse(data, character());
    set("BoxLoad", float(warehouse.load()));
    set("BoxMaxLoad", float(warehouse.maximum()));
}
void Player::close_warehouse() {
    if (!warehouse_open)
        return;
    warehouse_open = false;
    for (auto &packet : warehouse_view.close())
        send(std::move(packet));
}
void Player::open_warehouse(int target) {
    if (target != talking || !require_npc_service("Warehouse"))
        return;
    for (auto shelf = shop.begin(); shelf != shop.end(); ++shelf)
        send(protocol::Writer(0x1d).u8(std::stoi(shelf.key())).data);
    shop.clear();
    Warehouse warehouse(data, character());
    if (!warehouse_open) {
        int capacity = warehouse.capacity();
        for (auto item = character()["Warehouse"].begin(); item != character()["Warehouse"].end(); ++item)
            capacity = std::max(capacity, std::stoi(item.key()));
        warehouse_view = protocol::ViewSnapshot(26, capacity);
        warehouse_open = true;
        warehouse_projection();
    }
    warehouse_load();
    auto &rules = data.rules["Economy"];
    auto capacity = std::to_string(warehouse.capacity()),
         load = std::to_string(int(std::nearbyint(warehouse.maximum())));
    send(protocol::dialogue(
        target,
        Json::array({{0, 0,
                      "Click something in your bag to store it here. Click something in the warehouse to "
                      "take it back. It holds " +
                          capacity + " articles within " + load + " loads in total."},
                     {2, 13,
                      "Buy " + std::to_string(rules["WarehouseLoadLot"].get<int>()) + " more loads (" +
                          std::to_string(std::int64_t(rules["WarehouseLoadPrice"].get<int>()) *
                                         rules["WarehouseLoadLot"].get<int>()) +
                          " silver)"},
                     {2, 3, "Goodbye"}})));
}
void Player::warehouse_deposit(int view, int slot, int amount) {
    if (!warehouse_open || !require_npc_service("Warehouse") || (view != 1 && view != 2 && view != 3) || amount <= 0)
        return;
    Items items(data, character());
    auto &bag = items.slots(view);
    auto key = std::to_string(slot);
    if (!bag.contains(key))
        return;
    auto item = bag[key];
    amount = std::clamp(amount, 1, item.value("Amount", 1));
    if (!cursor.item.is_null() && cursor.item["Name"] == item["Name"])
        set_hand();
    Warehouse warehouse(data, character());
    int unit = data.catalog.value(item["Name"].get<std::string>(), Json::object()).value("Weight", 0);
    double room = warehouse.maximum() - warehouse.load();
    if (unit > 0 && double(unit) * amount > room) {
        amount = int(room / unit);
        if (amount <= 0) {
            send(protocol::system_message("Your warehouse cannot hold more than " +
                                          std::to_string(int(std::nearbyint(warehouse.maximum()))) +
                                          " loads."));
            return;
        }
    }
    if (!warehouse.store(Items::clone(item, amount))) {
        send(protocol::system_message(data.text("warehouse.full", "Your warehouse is full.")));
        return;
    }
    auto before = character();
    items.take(view, slot, amount);
    sync_inventory(before);
    warehouse_projection();
    warehouse_load();
    dirty = true;
}
void Player::warehouse_take(int slot, int amount) {
    if (!warehouse_open || !require_npc_service("Warehouse") || amount <= 0)
        return;
    auto &stored = character()["Warehouse"];
    auto key = std::to_string(slot);
    if (!stored.contains(key))
        return;
    auto item = stored[key];
    amount = std::min(amount, item.value("Amount", 1));
    Items items(data, character());
    auto before = character();
    int view = items.type(item["Name"]) == 10 ? 1 : 3;
    if (!items.give(Items::clone(item, amount), view)) {
        send(protocol::system_message(data.text("inventory.bagFull", "Your bag is full.")));
        return;
    }
    int remaining = item.value("Amount", 1) - amount;
    if (remaining > 0)
        stored[key]["Amount"] = remaining;
    else
        stored.erase(key);
    sync_inventory(before);
    warehouse_projection();
    warehouse_load();
    dirty = true;
}
bool Player::warehouse_select(int view, int how, int slot) {
    if (!warehouse_open || how != 0)
        return false;
    if (view == 26) {
        if (!cursor.item.is_null()) {
            auto held = cursor.item;
            int source = cursor.view, index = cursor.slot;
            set_hand();
            Items items(data, character());
            if ((source == 1 || source == 3) && items.slots(source).contains(std::to_string(index)) &&
                Items::same_state(items.slots(source)[std::to_string(index)], held))
                warehouse_deposit(source, index, held.value("Amount", 1));
        } else
            warehouse_take(slot, 2147483647);
        return true;
    }
    if (view != 1 && view != 2 && view != 3)
        return false;
    Items items(data, character());
    auto key = std::to_string(slot);
    if (!items.slots(view).contains(key))
        return false;
    warehouse_deposit(view, slot, items.slots(view)[key].value("Amount", 1));
    return true;
}
void Player::expand_warehouse() {
    if (!warehouse_open || !require_npc_service("Warehouse"))
        return;
    auto &rules = data.rules["Economy"];
    int lot = std::max(1, rules["WarehouseLoadLot"].get<int>());
    std::int64_t price = std::int64_t(rules["WarehouseLoadPrice"].get<int>()) * lot;
    int money = character()["Money"];
    if (money < price) {
        send(protocol::system_message(
            "It will cost you " + std::to_string(rules["WarehouseLoadPrice"].get<int>()) +
            " silver coins for one load: " + std::to_string(price) + " for " + std::to_string(lot) + "."));
        return;
    }
    character()["Money"] = money - price;
    character()["WarehouseLoad"] = character().value("WarehouseLoad", 0) + lot;
    set("Money", character()["Money"]);
    warehouse_load();
    dirty = true;
    send(protocol::system_message(
        "Your warehouse now holds " +
        std::to_string(int(std::nearbyint(Warehouse(data, character()).maximum()))) + " loads."));
}
} // namespace vco::game
