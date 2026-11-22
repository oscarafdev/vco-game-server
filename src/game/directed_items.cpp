#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::set_hand(Json item, int view, int slot) {
    send(protocol::Writer(0x20).u8(5).u32(1).data);
    cursor.item = std::move(item);
    cursor.view = cursor.slot = 0;
    if (cursor.item.is_null())
        return;
    if (!cursor.opened) {
        cursor.opened = true;
        send(protocol::Writer(0x1c).u8(5).u8(0).u16(1).data);
    }
    auto props = data.item_properties(cursor.item, 1);
    props["ItemSrcVID"] = view;
    send(data.packets.view_item(5, 1, props));
    cursor.view = view;
    cursor.slot = slot;
}
bool Player::pick_to_hand(int view, int slot, int amount) {
    if (leaving || properties.value("HP", 0) <= 0 || trading() || stall.open || amount <= 0 ||
        (view != 1 && view != 3))
        return false;
    Items items(data, character());
    auto &bag = items.slots(view);
    auto key = std::to_string(slot);
    if (!bag.contains(key))
        return false;
    set_hand(Items::clone(bag[key], std::min(amount, bag[key].value("Amount", 1))), view, slot);
    return true;
}
void Player::place_held(const std::string &destination) {
    if (cursor.item.is_null())
        return;
    auto held = cursor.item;
    int view = cursor.view, slot = cursor.slot;
    set_hand();
    if (leaving || properties.value("HP", 0) <= 0 || trading() || stall.open || !slot)
        return;
    Items items(data, character());
    auto &bag = items.slots(view);
    auto key = std::to_string(slot);
    if (!bag.contains(key) || !Items::same_state(bag[key], held) ||
        bag[key].value("Amount", 1) < held.value("Amount", 1))
        return;
    if (destination == "a" && view == 1)
        inventory_command({"Select", "1", "2", key});
    else if (destination == "A" || destination == "I")
        send(protocol::system_message(
            data.text("item.unsupportedDestination", "This destination is not available for this item."), 1));
}
bool Player::directed_item_command(const std::vector<std::string> &words) {
    auto &name = words[0];
    if (name == "Chuck" && words.size() == 1) {
        set_hand();
        return true;
    }
    if (name == "HandTo" && words.size() == 2 &&
        (words[1] == "a" || words[1] == "i" || words[1] == "A" || words[1] == "I")) {
        place_held(words[1]);
        return true;
    }
    if (name == "TakeUp" && words.size() == 4) {
        int view = std::stoi(words[1]), slot = std::stoi(words[2]), amount = std::stoi(words[3]);
        if (view == 26) {
            warehouse_take(slot, amount);
            return true;
        }
        Items items(data, character());
        if (view == 3 && items.slots(3).contains(std::to_string(slot)))
            pick_to_hand(3, slot,
                         std::clamp(amount, 1, items.slots(3)[std::to_string(slot)].value("Amount", 1)));
        return true;
    }
    if (name == "HandToShortcut" && words.size() == 2) {
        if (!cursor.item.is_null()) {
            inventory_command({"AddShortcut", words[1], "3", cursor.item["Name"]});
            set_hand();
        }
        return true;
    }
    if (name == "UseTo" && words.size() == 3) {
        int view = std::stoi(words[1]), slot = std::stoi(words[2]);
        set_hand();
        if (leaving || properties.value("HP", 0) <= 0 || trading() || stall.open)
            return true;
        bool self = exchange_target == 0 || exchange_target == 1 || exchange_target == object;
        Items items(data, character());
        if (view == 3 && self && items.slots(3).contains(std::to_string(slot))) {
            use_item(slot);
            return true;
        }
        send(protocol::system_message(
            data.text("item.invalidTarget", "That item cannot be used on this target."), 1));
        return true;
    }
    if (name == "UseToBoxItem" && words.size() == 5) {
        set_hand();
        if (!leaving && properties.value("HP", 0) > 0 && !trading() && !stall.open)
            send(protocol::system_message(
                data.text("item.noTargetEffect", "No effect is available for that item combination."), 1));
        return true;
    }
    return false;
}
} // namespace vco::game
