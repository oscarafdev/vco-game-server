#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
std::string Player::trade_problem(Player &receiver) {
    if (leaving || receiver.leaving || !fault.empty() || !receiver.fault.empty() || scene != receiver.scene)
        return "The trade failed: the other player is gone.";
    if (sea || receiver.sea || properties.value("HP", 0) <= 0 || receiver.properties.value("HP", 0) <= 0 ||
        !within_trade_range(receiver))
        return data.text("trade.tooFar", "The trade failed: move closer to the other player.");
    auto name = character()["Name"].get<std::string>(),
         other = receiver.character()["Name"].get<std::string>();
    if (trade.money < 0 || trade.money > character()["Money"].get<int>())
        return "The trade failed: " + name + " does not have enough money.";
    if (std::int64_t(receiver.character()["Money"].get<int>()) - receiver.trade.money + trade.money >
        data.rules["Economy"]["SilverCap"].get<int>())
        return "The trade failed: " + other + " cannot carry that much money.";
    Items items(data, character());
    Json incoming = Json::array(), outgoing = Json::array();
    for (auto &[index, offer] : trade.offers) {
        (void)index;
        auto &bag = items.slots(offer.view);
        auto key = std::to_string(offer.slot);
        if (offer.amount <= 0 || !bag.contains(key) || !Items::same_state(bag[key], offer.item) ||
            bag[key].value("Amount", 1) < offer.amount)
            return "The trade failed: " + name + " no longer has the offered articles.";
        incoming.push_back(Items::clone(offer.item, offer.amount));
    }
    for (auto &[index, offer] : receiver.trade.offers) {
        (void)index;
        outgoing.push_back({{"View", offer.view}, {"Slot", offer.slot}, {"Amount", offer.amount}});
    }
    if (!receiver.can_receive(incoming, Json::array(), outgoing))
        return data.text("trade.noCapacity",
                         "The trade failed: the recipient has insufficient space or carrying capacity.");
    return {};
}
bool Player::prepare_trade(Player &partner) {
    auto problem = trade_problem(partner);
    if (problem.empty())
        problem = partner.trade_problem(*this);
    if (!problem.empty()) {
        reset_trade_confirmation();
        send(protocol::system_message(problem));
        partner.send(protocol::system_message(problem));
        return false;
    }
    auto mine = trade.offers, theirs = partner.trade.offers;
    int my_money = trade.money, their_money = partner.trade.money;
    end_trade();
    partner.end_trade();
    auto before = character(), other_before = partner.character();
    Items first(data, character()), second(data, partner.character());
    for (auto &[id, offer] : mine) {
        (void)id;
        if (!first.take(offer.view, offer.slot, offer.amount))
            throw std::runtime_error("Validated sender trade item disappeared");
    }
    for (auto &[id, offer] : theirs) {
        (void)id;
        if (!second.take(offer.view, offer.slot, offer.amount))
            throw std::runtime_error("Validated recipient trade item disappeared");
    }
    sync_inventory(before);
    partner.sync_inventory(other_before);
    Json incoming = Json::array(), outgoing = Json::array();
    for (auto &[id, offer] : mine) {
        (void)id;
        outgoing.push_back(Items::clone(offer.item, offer.amount));
    }
    for (auto &[id, offer] : theirs) {
        (void)id;
        incoming.push_back(Items::clone(offer.item, offer.amount));
    }
    partner.receive_products(outgoing);
    receive_products(incoming);
    if (my_money != their_money) {
        character()["Money"] = character()["Money"].get<int>() - my_money + their_money;
        partner.character()["Money"] = partner.character()["Money"].get<int>() - their_money + my_money;
        set("Money", character()["Money"]);
        partner.set("Money", partner.character()["Money"]);
    }
    return true;
}
void Player::confirm_trade() {
    auto partner = trade.partner.lock();
    if (!partner)
        return;
    if (!trade.ready || !partner->trade.ready) {
        send(protocol::system_message(data.text(
            "trade.bothConfirm", "Both sides have to tick Confirm before the trade can be completed.")));
        trade_state();
        return;
    }
    trade.confirmed = true;
    trade_state();
    if (!partner->trade.confirmed) {
        partner->send(protocol::system_message(character()["Name"].get<std::string>() +
                                               " is ready to complete the trade. Click OK to finish."));
        return;
    }
    auto self = data.world->player(session);
    auto mine = trade.generation, theirs = partner->trade.generation;
    ActorOperation operation{
        {self, partner},
        "trade",
        [self, partner, mine, theirs] {
            if (self->trade.generation != mine || partner->trade.generation != theirs ||
                self->trade.partner.lock() != partner || partner->trade.partner.lock() != self ||
                !self->trade.ready || !partner->trade.ready || !self->trade.confirmed ||
                !partner->trade.confirmed)
                return false;
            return self->prepare_trade(*partner);
        },
        [self, partner](bool success) {
            if (success) {
                self->send(protocol::system_message(
                    "The trade with " + partner->character()["Name"].get<std::string>() + " is complete."));
                partner->send(protocol::system_message(
                    "The trade with " + self->character()["Name"].get<std::string>() + " is complete."));
            } else if (self->leaving || partner->leaving)
                self->cancel_trade("The trade failed: the other player is gone.");
        }};
    if (!transact || !transact(std::move(operation))) {
        reset_trade_confirmation();
        send(protocol::system_message(data.text("trade.failed", "The trade could not be completed.")));
    }
}
} // namespace vco::game
