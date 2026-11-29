#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
void Player::offer_trade_item(int view, int slot, int amount) {
    auto partner = trade.partner.lock();
    if (!partner)
        return;
    if (trade.ready) {
        send(protocol::system_message(
            data.text("trade.untickConfirm", "Untick Confirm before changing your offer.")));
        return;
    }
    if (view != 1 && view != 3) {
        send(protocol::system_message(
            data.text("trade.bagOnly", "Choose an item or equipment from your bag.")));
        return;
    }
    Items items(data, character());
    auto key = std::to_string(slot);
    if (!items.slots(view).contains(key))
        return;
    auto item = items.slots(view)[key];
    if (view == 1 && item.value("Amount", 1) != 1)
        return;
    int index = 0, offered = 0;
    for (auto &[id, offer] : trade.offers)
        if (offer.view == view && offer.slot == slot) {
            index = id;
            offered = offer.amount;
            break;
        }
    int available = item.value("Amount", 1) - offered;
    if (amount <= 0)
        amount = available;
    if (available <= 0 || amount > available) {
        send(protocol::system_message(data.text("trade.notEnoughItems", "You do not have that many.")));
        return;
    }
    if (index) {
        auto &offer = trade.offers.at(index);
        offer.amount += amount;
        send(data.packets.view_item(12, index, Json{{"Amount", offer.amount}}, true));
        partner->send(data.packets.view_item(13, index, Json{{"Amount", offer.amount}}, true));
    } else {
        int slots = data.trade_rules["TradeSlots"];
        for (int id = 1; id <= slots; ++id)
            if (!trade.offers.contains(id)) {
                index = id;
                break;
            }
        if (!index) {
            send(protocol::system_message(data.text("trade.windowFull", "The trade window is full.")));
            return;
        }
        trade.offers.emplace(index, TradeOffer{view, slot, amount, item});
        auto shown = data.item_properties(Items::clone(item, amount), index);
        send(data.packets.view_item(12, index, shown));
        partner->send(data.packets.view_item(13, index, shown));
    }
    reset_trade_confirmation();
}
void Player::withdraw_trade_item(int slot) {
    auto partner = trade.partner.lock();
    if (!partner || !trade.offers.contains(slot))
        return;
    if (trade.ready) {
        send(protocol::system_message(
            data.text("trade.untickConfirm", "Untick Confirm before changing your offer.")));
        return;
    }
    trade.offers.erase(slot);
    send(protocol::Writer(0x20).u8(12).u32(slot).data);
    partner->send(protocol::Writer(0x20).u8(13).u32(slot).data);
    reset_trade_confirmation();
}
bool Player::trade_select(int view, int slot) {
    if (view != 12 && view != 13)
        return false;
    if (view == 12 && trading())
        withdraw_trade_item(slot);
    return true;
}
void Player::offer_trade_money(int amount) {
    auto partner = trade.partner.lock();
    if (!partner) {
        send(protocol::system_message(data.text("trade.notTrading", "You are not trading.")));
        return;
    }
    if (trade.ready) {
        send(protocol::system_message(
            data.text("trade.untickConfirm", "Untick Confirm before changing your offer.")));
        return;
    }
    if (amount < 0 || amount > character()["Money"].get<int>()) {
        send(protocol::system_message(data.text("money.notEnough", "Not enough money.")));
        return;
    }
    trade.money = amount;
    send(protocol::system_message("You offer " + std::to_string(amount) + " gold."));
    partner->send(protocol::system_message(character()["Name"].get<std::string>() + " offers " +
                                           std::to_string(amount) + " gold."));
    reset_trade_confirmation();
}
void Player::ready_trade(bool ready) {
    auto partner = trade.partner.lock();
    if (!partner)
        return;
    trade.ready = ready;
    if (!ready) {
        trade.confirmed = false;
        partner->trade.confirmed = false;
    }
    trade_state();
    partner->trade_state();
}
} // namespace vco::game
