#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
std::string article_key(const std::string &text) {
    auto bytes = protocol::latin1(text);
    std::string result;
    for (unsigned char c : bytes) {
        if (c == 3 || c == 0x85 || c == 0xa0 || (c >= 9 && c <= 13) || c == 32)
            continue;
        if ((c >= 'A' && c <= 'Z') || (c >= 0xc0 && c <= 0xde && c != 0xd7))
            c += 32;
        result += static_cast<char>(c);
    }
    return protocol::utf8(std::span(reinterpret_cast<const std::uint8_t *>(result.data()), result.size()));
}
void Player::ensure_stall_view() {
    if (stall.view_open)
        return;
    stall.view_open = true;
    send(protocol::Writer(0x1c)
             .u8(data.stall_rules["StallView"])
             .u8(0)
             .u16(data.stall_rules["StallSlots"])
             .data);
}
Json Player::stall_properties(const StallEntry &entry, int slot) const {
    auto result = data.item_properties(
        Json{{"Name", entry.name}, {"Photo", entry.photo}, {"Amount", entry.amount}}, slot, entry.price);
    result["AmountStall"] = entry.published_done;
    result["SelectState"] = entry.buying ? data.stall_rules["StallBuyEntry"].get<int>() : 0;
    return result;
}
bool Player::stall_refused() {
    if (!stall.open)
        return false;
    send(protocol::system_message(data.text("stall.vending", "Vending, unable to operate.")));
    return true;
}
bool Player::valid_stall_entry(const StallEntry &entry) {
    if (entry.buying)
        return entry.price > 0 && entry.amount > 0;
    auto &bag = character()["Items"];
    auto key = std::to_string(entry.bag_slot);
    return bag.contains(key) && bag[key]["Name"] == entry.name &&
           bag[key].value("Amount", 1) >= entry.remaining() && entry.remaining() > 0;
}
void Player::stall_sell(int view, int slot, int amount, int price) {
    ensure_stall_view();
    if (stall_refused())
        return;
    auto say = [&](const char *text) { send(protocol::system_message(text)); };
    if (price < 0 || amount <= 0) {
        say("Enter a selling price and a selling amount.");
        return;
    }
    int listing = 0;
    if (view == data.stall_rules["StallView"]) {
        auto it = stall.entries.find(slot);
        if (it == stall.entries.end() || it->second.buying)
            return;
        listing = slot;
        slot = it->second.bag_slot;
        if (!character()["Items"].contains(std::to_string(slot)) ||
            character()["Items"][std::to_string(slot)]["Name"] != it->second.name) {
            remove_stall_entry(listing);
            return;
        }
    } else if (view != 3) {
        say("Only articles from the Item tab can be put on sale.");
        return;
    }
    auto key = std::to_string(slot);
    auto &bag = character()["Items"];
    if (!bag.contains(key))
        return;
    auto &item = bag[key];
    if (amount > item.value("Amount", 1)) {
        say("You do not have this much amount!");
        return;
    }
    if (!listing)
        for (auto &[id, entry] : stall.entries)
            if (!entry.buying && entry.bag_slot == slot) {
                listing = id;
                break;
            }
    bool update = listing != 0;
    if (!listing) {
        auto count = std::count_if(stall.entries.begin(), stall.entries.end(),
                                   [](auto &pair) { return !pair.second.buying; });
        if (count >= properties.value("StallSellMax", 4)) {
            say("You have reached the upper limit of the selling amount.");
            return;
        }
        for (int id = 1; id <= data.stall_rules["StallSlots"].get<int>(); ++id)
            if (!stall.entries.contains(id)) {
                listing = id;
                break;
            }
        if (!listing)
            return;
        stall.entries[listing] = {false, slot, item["Name"], item.value("Photo", 0), amount, 0, price};
    } else {
        auto &entry = stall.entries.at(listing);
        entry.amount = amount;
        entry.done = entry.published_done = 0;
        entry.price = price;
    }
    ++stall.generation;
    send(data.packets.view_item(data.stall_rules["StallView"], listing,
                                stall_properties(stall.entries.at(listing), listing), update));
}
void Player::check_stall_buy(int slot, const std::string &typed) {
    ensure_stall_view();
    if (stall_refused() || slot < 1 || slot > data.stall_rules["StallSlots"].get<int>())
        return;
    auto key = article_key(typed);
    std::string name;
    if (!key.empty())
        for (auto it = data.items["Goods"].begin(); it != data.items["Goods"].end(); ++it)
            if (article_key(it.key()) == key) {
                name = it.key();
                break;
            }
    if (name.empty() && data.stall_rules["ArticleNames"].contains(key))
        name = data.stall_rules["ArticleNames"][key];
    if (name.empty()) {
        auto display = typed;
        std::replace(display.begin(), display.end(), char(3), ' ');
        send(protocol::system_message("There is no article called '" + display + "'."));
        return;
    }
    if (stall.entries.contains(slot)) {
        if (!stall.entries.at(slot).buying)
            return;
        remove_stall_entry(slot);
    }
    auto count = std::count_if(stall.entries.begin(), stall.entries.end(),
                               [](auto &pair) { return pair.second.buying; });
    if (count >= properties.value("StallBuyMax", 4)) {
        send(protocol::system_message(
            data.text("stall.purchaseLimit", "You have reached the upper limit of the purchased amount.")));
        return;
    }
    auto goods = data.items["Goods"][name];
    stall.entries[slot] = {true, 0, name, goods.value("Photo", 0), 1, 0, goods.value("Price", 10)};
    ++stall.generation;
    send(data.packets.view_item(data.stall_rules["StallView"], slot,
                                stall_properties(stall.entries.at(slot), slot)));
}
void Player::stall_buy(int slot, int amount, int price) {
    ensure_stall_view();
    if (stall_refused())
        return;
    auto it = stall.entries.find(slot);
    if (it == stall.entries.end() || !it->second.buying) {
        send(protocol::system_message(
            data.text("stall.checkFirst", "Click Check first to verify the article you want to purchase.")));
        return;
    }
    if (amount <= 0 || price <= 0) {
        send(protocol::system_message(data.text(
            "stall.enterPriceAmount", "Enter the marked price and the amount of the purchased article.")));
        return;
    }
    it->second.amount = amount;
    it->second.price = price;
    it->second.done = it->second.published_done = 0;
    ++stall.generation;
    send(data.packets.view_item(data.stall_rules["StallView"], slot, stall_properties(it->second, slot),
                                true));
}
} // namespace vco::game
