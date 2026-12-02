#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void Player::buy_from_stall(int slot, int amount) {
    auto owner = booth_owner();
    if (!owner)
        return;
    auto it = owner->stall.entries.find(slot);
    if (it == owner->stall.entries.end())
        return;
    if (it->second.buying) {
        send(protocol::system_message(data.text(
            "stall.useSell",
            "This article is being purchased by the stall. Choose Sell and click the article in your bag.")));
        return;
    }
    exchange_stall_item(owner, slot, it->second.bag_slot, amount, true);
}
void Player::sell_to_stall(int view, int slot, int amount) {
    auto owner = booth_owner();
    auto key = std::to_string(slot);
    if (!owner || view != 3 || !character()["Items"].contains(key))
        return;
    for (auto &[id, entry] : owner->stall.entries)
        if (entry.buying && entry.remaining() > 0 && character()["Items"][key]["Name"] == entry.name) {
            exchange_stall_item(owner, id, slot, amount, false);
            return;
        }
    send(
        protocol::system_message(data.text("stall.notBuying", "This stall does not purchase that article.")));
}
void Player::exchange_stall_item(const std::shared_ptr<Player> &owner, int listing, int bag_slot, int amount,
                                 bool buying) {
    auto self = data.world->player(session);
    auto generation = owner->stall.generation;
    auto key = std::to_string(bag_slot);
    auto &source = buying ? owner->character()["Items"] : character()["Items"];
    Json expected = source.contains(key) ? source[key] : Json{};
    auto result = std::make_shared<std::pair<int, std::int64_t>>(0, 0);
    ActorOperation operation{
        {self, owner},
        "stall",
        [self, owner, generation, listing, bag_slot, amount, buying, expected, result] {
            if (owner->stall.generation != generation || self->booth_owner() != owner)
                return false;
            auto it = owner->stall.entries.find(listing);
            if (it == owner->stall.entries.end())
                return false;
            auto &entry = it->second;
            if (entry.buying == buying)
                return false;
            auto say = [&](const std::string &text) {
                self->send(protocol::system_message(text));
                return false;
            };
            if (entry.remaining() <= 0)
                return say("Sold out.");
            auto sender = buying ? owner : self, receiver = buying ? self : owner;
            Items items(self->data, sender->character());
            auto &bag = items.slots(3);
            auto key = std::to_string(bag_slot);
            if (expected.is_null() || !bag.contains(key) || !Items::same_state(bag[key], expected) ||
                bag[key]["Name"] != entry.name)
                return say(buying ? "Sold out." : "You no longer have that article.");
            int limit = buying ? entry.remaining() : std::min(entry.remaining(), bag[key].value("Amount", 1));
            if (limit <= 0)
                return false;
            int count = std::clamp(amount, 1, limit);
            if (bag[key].value("Amount", 1) < count)
                return say("Sold out.");
            std::int64_t cost = std::int64_t(entry.price) * count;
            auto payer = buying ? self : owner, payee = buying ? owner : self;
            if (cost < 0 || cost > payer->character()["Money"].get<int>())
                return say("Not enough money.");
            if (std::int64_t(payee->character()["Money"].get<int>()) + cost >
                self->data.rules["Economy"]["SilverCap"].get<int>())
                return say(payee->character()["Name"].get<std::string>() + " cannot carry more money.");
            auto item = Items::clone(bag[key], count);
            if (!receiver->can_receive(Json::array({item})))
                return say("The recipient's bag is full.");
            auto before = sender->character();
            if (!items.take(3, bag_slot, count))
                throw std::runtime_error("Validated stall stock disappeared");
            sender->sync_inventory(before);
            receiver->receive_products(Json::array({item}));
            payer->character()["Money"] = payer->character()["Money"].get<int>() - cost;
            payee->character()["Money"] = payee->character()["Money"].get<int>() + cost;
            payer->set("Money", payer->character()["Money"]);
            payee->set("Money", payee->character()["Money"]);
            entry.done += count;
            *result = {count, cost};
            return true;
        },
        [self, owner, listing, buying, result](bool success) {
            if (!success)
                return;
            owner->stall_progress(listing);
            auto text = self->character()["Name"].get<std::string>();
            text += buying ? " bought " : " sold you ";
            text += std::to_string(result->first);
            text += " articles for ";
            text += std::to_string(result->second);
            text += " gold.";
            owner->send(protocol::system_message(text));
        }};
    if (!transact || !transact(std::move(operation)))
        send(protocol::system_message(
            data.text("stall.transactionFailed", "The stall transaction could not be completed.")));
}
} // namespace vco::game
