#include "vco/game/command_arguments.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
#include <charconv>
namespace vco::game {
void Player::remove_stall_entry(int slot) {
    if (!stall.entries.erase(slot))
        return;
    ++stall.generation;
    send(protocol::Writer(0x20).u8(data.stall_rules["StallView"]).u32(slot).data);
    for (auto &p : data.world->players())
        if (p->stall.browsing.lock().get() == this)
            p->send(protocol::Writer(0x20).u8(16).u32(slot).data);
}
void Player::stall_progress(int slot) {
    auto it = stall.entries.find(slot);
    if (it == stall.entries.end())
        return;
    it->second.published_done = it->second.done;
    Json update = {{"AmountStall", it->second.published_done}};
    send(data.packets.view_item(data.stall_rules["StallView"], slot, update, true));
    for (auto &p : data.world->players())
        if (p->stall.browsing.lock().get() == this)
            p->send(data.packets.view_item(16, slot, update, true));
}
void Player::start_stall(int repair_price, std::string info) {
    ensure_stall_view();
    if (stall.open)
        return;
    if (sea) {
        send(protocol::system_message(data.text("stall.notAtSea", "This function cannot be used at sea.")));
        return;
    }
    if (trading()) {
        send(protocol::system_message(
            data.text("stall.notWhileTrading", "You cannot open a stall while trading.")));
        return;
    }
    std::vector<int> invalid;
    for (auto &[id, entry] : stall.entries)
        if (!valid_stall_entry(entry))
            invalid.push_back(id);
    for (int id : invalid)
        remove_stall_entry(id);
    if (stall.entries.empty()) {
        send(protocol::system_message(data.text(
            "stall.needArticles", "Put at least one article on sale or on the purchase list first.")));
        return;
    }
    close_booth();
    close_menu();
    set_hand();
    trade.requested.reset();
    cancel_interaction();
    stop();
    std::replace(info.begin(), info.end(), char(3), ' ');
    auto first = info.find_first_not_of(" \t\r\n");
    auto last = info.find_last_not_of(" \t\r\n");
    info = first == std::string::npos ? "" : info.substr(first, last - first + 1);
    info = protocol::truncate_latin1(info, data.stall_rules["StallInfoLength"]);
    if (info.empty())
        info = character()["Name"].get<std::string>() + "'s stall";
    stall.open = true;
    stall.repair_price = repair_price > 0 ? repair_price : -1;
    ++stall.generation;
    set("StallInfo", info);
    set("SelectState", data.stall_rules["StallState"]);
}
void Player::stop_stall() {
    if (!stall.open)
        return;
    stall.open = false;
    stall.repair_price = -1;
    ++stall.generation;
    for (auto &p : data.world->players())
        if (p->stall.browsing.lock().get() == this)
            p->close_booth();
    set("SelectState", 0);
    set("StallInfo", "");
    std::vector<int> invalid;
    for (auto &[id, entry] : stall.entries) {
        if (entry.remaining() <= 0 || !valid_stall_entry(entry))
            invalid.push_back(id);
        else if (entry.done > 0) {
            entry.amount = entry.remaining();
            entry.done = entry.published_done = 0;
            send(
                data.packets.view_item(data.stall_rules["StallView"], id, stall_properties(entry, id), true));
        }
    }
    for (int id : invalid)
        remove_stall_entry(id);
}
void Player::close_booth() {
    if (stall.browsing.expired())
        return;
    stall.browsing.reset();
    send(protocol::Writer(0x1d).u8(16).data);
}
void Player::open_booth(const std::shared_ptr<Player> &owner) {
    if (owner.get() == this || !owner->stall.open || owner->scene != scene || owner->leaving || trading() ||
        stall.open)
        return;
    close_booth();
    close_menu();
    stall.browsing = owner;
    send(protocol::Writer(0x1c).u8(16).u8(0).u16(data.stall_rules["StallSlots"]).data);
    send(data.packets.view_properties(16, Json{{"RepairPrice", owner->stall.repair_price}}));
    for (auto &[slot, entry] : owner->stall.entries)
        send(data.packets.view_item(16, slot, stall_properties(entry, slot)));
}
std::shared_ptr<Player> Player::booth_owner() {
    auto owner = stall.browsing.lock();
    if (!owner)
        return {};
    if (owner->stall.open && !owner->leaving && owner->fault.empty() && !leaving && fault.empty() &&
        owner->scene == scene && properties.value("HP", 0) > 0 && owner->properties.value("HP", 0) > 0 &&
        !sea && !trading() && !stall.open && within_trade_range(*owner))
        return owner;
    close_booth();
    send(protocol::system_message(data.text("stall.closed", "The stall is closed.")));
    return {};
}
bool Player::stall_command(const std::vector<std::string> &w) {
    auto join = [&](std::size_t from) {
        std::string text;
        for (auto i = from; i < w.size(); ++i) {
            if (i > from)
                text += ' ';
            text += w[i];
        }
        return text;
    };
    if (w[0] == "StartStall") {
        int price = 0;
        std::size_t from = 1;
        if (w.size() > 1) {
            auto value = integer_argument(w[1]);
            if (value) {
                price = *value;
                from = 2;
            }
        }
        start_stall(price, join(from));
        return true;
    }
    if (w[0] == "StopStall") {
        stop_stall();
        return true;
    }
    if (w[0] == "StallSell" && w.size() == 5) {
        auto values = integer_arguments(w, 4);
        if (!values)
            return false;
        stall_sell((*values)[0], (*values)[1], (*values)[2], (*values)[3]);
        return true;
    }
    if (w[0] == "StallBuy" && w.size() == 4) {
        auto values = integer_arguments(w, 3);
        if (!values)
            return false;
        stall_buy((*values)[0], (*values)[1], (*values)[2]);
        return true;
    }
    if (w[0] == "CheckStallBuy" && w.size() >= 3) {
        auto slot = integer_argument(w[1]);
        if (!slot)
            return false;
        check_stall_buy(*slot, join(2));
        return true;
    }
    if (w[0] == "CancelStallItem" && w.size() == 2) {
        auto slot = integer_argument(w[1]);
        if (!slot)
            return false;
        if (!stall_refused())
            remove_stall_entry(*slot);
        return true;
    }
    return false;
}
} // namespace vco::game
