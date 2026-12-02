#include "vco/game/money_transfer.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
namespace {
void send_money(const std::shared_ptr<Player> &self, CharacterAddress recipient, const std::string &name,
                int amount) {
    if (!self || self->leaving || !self->fault.empty())
        return;
    if (!recipient.actor || recipient.actor->account == self->account ||
        recipient.actor->active_character() != recipient.slot) {
        self->send(protocol::system_message(name + " is not online."));
        return;
    }
    if (amount <= 0 || amount > self->character()["Money"].get<int>()) {
        self->send(protocol::system_message(self->data.text("money.notEnough", "Not enough money.")));
        return;
    }
    ActorOperation operation{
        {self, recipient.actor},
        "send-money",
        [self, recipient, amount] {
            auto local = std::dynamic_pointer_cast<Player>(recipient.actor);
            if (local && self->data.world->player(local->session) != local)
                return false;
            if (amount > self->character()["Money"].get<int>()) {
                self->send(protocol::system_message(self->data.text("money.notEnough", "Not enough money.")));
                return false;
            }
            auto balance = std::int64_t(recipient.character()["Money"].get<int>()) + amount;
            // Apply the existing silver limit before debiting; a saturated recipient must not destroy coins.
            if (balance > self->data.rules["Economy"]["SilverCap"].get<int>()) {
                self->send(protocol::system_message(recipient.character()["Name"].get<std::string>() +
                                                    " cannot carry more money."));
                return false;
            }
            self->character()["Money"] = self->character()["Money"].get<int>() - amount;
            recipient.character()["Money"] = balance;
            self->set("Money", self->character()["Money"]);
            if (local)
                local->set("Money", recipient.character()["Money"]);
            return true;
        },
        [self, recipient, amount](bool success) {
            if (!success)
                return;
            self->send(protocol::system_message("You sent " + std::to_string(amount) + " gold to " +
                                                recipient.character()["Name"].get<std::string>() + "."));
            recipient.actor->send(protocol::system_message(self->character()["Name"].get<std::string>() +
                                                           " sent you " + std::to_string(amount) + " gold."));
        }};
    if (!self->transact || !self->transact(std::move(operation)))
        self->send(protocol::system_message(
            self->data.text("money.transferFailed", "The money transfer could not be completed.")));
}
} // namespace
void transfer_money(Player &sender, const std::string &name, int amount) {
    auto self = sender.data.world->player(sender.session), local = sender.data.world->by_name(name);
    if (local) {
        send_money(self, {local, local->slot}, name, amount);
        return;
    }
    if (!sender.resolve_characters) {
        sender.send(protocol::system_message(name + " is not online."));
        return;
    }
    sender.resolve_characters({name}, [self, name, amount](auto targets, std::string error) {
        if (!self || self->leaving)
            return;
        if (!error.empty() || targets.size() != 1) {
            self->send(protocol::system_message(name + " is not online."));
            return;
        }
        send_money(self, targets.front(), name, amount);
    });
}
} // namespace vco::game
