#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
bool Player::within_trade_range(const Player &other) const {
    auto mine = motion.now(), theirs = other.motion.now();
    float radius = data.trade_rules["TradeRange"];
    return std::hypot(mine.x - theirs.x, mine.z - theirs.z) <= radius;
}
void Player::request_trade(const std::shared_ptr<Player> &target) {
    auto say = [&](const std::string &message) { send(protocol::system_message(message)); };
    if (!target || target.get() == this || target->leaving || target->scene != scene) {
        say("Select the player you want to trade with first.");
        return;
    }
    if (leaving || properties.value("HP", 0) <= 0 || target->properties.value("HP", 0) <= 0 || sea ||
        target->sea)
        return;
    if (trading()) {
        say("You are already trading.");
        return;
    }
    std::string name = target->character()["Name"];
    if (stall.open || target->stall.open) {
        say("You cannot trade while vending.");
        return;
    }
    if (target->trading()) {
        say(name + " is busy trading.");
        return;
    }
    if (!within_trade_range(*target)) {
        say(name + " is too far away.");
        return;
    }
    auto self = data.world->player(session);
    if (target->trade.requested.lock() == self) {
        begin_trade(target);
        target->begin_trade(self);
        return;
    }
    if (!target->trade.enabled) {
        say(name + " refuses trade requests.");
        return;
    }
    trade.requested = target;
    say("You asked " + name + " to trade. The trade starts when " + name +
        " selects you and clicks Exchange.");
    target->send(protocol::system_message(
        character()["Name"].get<std::string>() + " wants to trade with you. Select " +
        character()["Name"].get<std::string>() + " and click Exchange to accept."));
}
void Player::begin_trade(const std::shared_ptr<Player> &partner) {
    close_booth();
    cancel_interaction();
    close_menu();
    set_hand();
    trade.partner = partner;
    trade.requested.reset();
    trade.offers.clear();
    trade.money = 0;
    trade.ready = false;
    trade.confirmed = false;
    ++trade.generation;
    int slots = data.trade_rules["TradeSlots"];
    send(protocol::Writer(0x1c).u8(13).u8(0).u16(slots).data);
    send(protocol::Writer(0x1c).u8(12).u8(0).u16(slots).data);
    trade_state();
    send(protocol::system_message("You are trading with " + partner->character()["Name"].get<std::string>() +
                                  "."));
}
void Player::end_trade() {
    if (!trading())
        return;
    trade.partner.reset();
    trade.offers.clear();
    trade.money = 0;
    trade.ready = false;
    trade.confirmed = false;
    ++trade.generation;
    send(protocol::Writer(0x1d).u8(12).data);
    send(protocol::Writer(0x1d).u8(13).data);
}
void Player::cancel_trade(const std::string &reason) {
    auto partner = trade.partner.lock();
    if (!partner)
        return;
    end_trade();
    partner->end_trade();
    send(protocol::system_message(reason.empty() ? "The trade was cancelled." : reason));
    partner->send(protocol::system_message(
        reason.empty() ? character()["Name"].get<std::string>() + " cancelled the trade." : reason));
}
void Player::trade_state() {
    auto partner = trade.partner.lock();
    if (!partner)
        return;
    send(data.packets.view_properties(
        12,
        Json{{"IsReady", trade.ready ? 1 : 0}, {"IsOk", trade.confirmed ? 1 : 0}, {"Money", trade.money}}));
    send(data.packets.view_properties(
        13, Json{{"IsReady", partner->trade.ready ? 1 : 0}, {"Money", partner->trade.money}}));
}
void Player::reset_trade_confirmation() {
    auto partner = trade.partner.lock();
    if (!partner)
        return;
    bool changed = trade.ready || trade.confirmed || partner->trade.ready || partner->trade.confirmed;
    trade.ready = trade.confirmed = partner->trade.ready = partner->trade.confirmed = false;
    if (changed) {
        trade_state();
        partner->trade_state();
    }
}
bool Player::trade_command(const std::vector<std::string> &words) {
    auto &name = words[0];
    if (name == "Exchange") {
        auto target =
            words.size() > 1 ? data.world->by_name(words[1]) : data.world->by_object(exchange_target);
        if (!target && words.size() == 1)
            target = data.world->by_object(selected_player);
        request_trade(target);
        return true;
    }
    if (name == "Switch" && words.size() == 2 && words[1] == "Exchange") {
        trade.enabled = !trade.enabled;
        set("EnableExchange", trade.enabled ? 1 : 0);
        send(protocol::system_message(trade.enabled ? "You now accept trade requests."
                                                    : "You now refuse trade requests."));
        return true;
    }
    if (name == "SetExchange" && (words.size() == 3 || words.size() == 4)) {
        offer_trade_item(std::stoi(words[1]), std::stoi(words[2]),
                         words.size() == 4 ? std::stoi(words[3]) : 0);
        return true;
    }
    if (name == "SureExchange") {
        ready_trade(true);
        return true;
    }
    if (name == "CancelSureExchange") {
        ready_trade(false);
        return true;
    }
    if (name == "DoExchange") {
        confirm_trade();
        return true;
    }
    if (name == "CancelExchange") {
        cancel_trade();
        return true;
    }
    if (name == "ExchangeMoney" && words.size() == 2) {
        offer_trade_money(std::stoi(words[1]));
        return true;
    }
    return false;
}
} // namespace vco::game
