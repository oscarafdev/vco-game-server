#include "vco/game/equipment_state.hpp"
#include "vco/game/items.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
void Player::repair_at_stall(int view, int slot) {
    auto owner = booth_owner();
    if (!owner)
        return;
    auto self = data.world->player(session);
    auto generation = owner->stall.generation;
    Json expected;
    if (view == 1 || view == 4) {
        Items items(data, character());
        auto &bag = items.slots(view);
        if (bag.contains(std::to_string(slot)))
            expected = bag[std::to_string(slot)];
    }
    int price = owner->stall.repair_price;
    ActorOperation operation{
        {self, owner},
        "stall-repair",
        [self, owner, generation, view, slot, price, expected] {
            if (owner->stall.generation != generation || self->booth_owner() != owner)
                return false;
            auto say = [&](const std::string &text) {
                self->send(protocol::system_message(text));
                return false;
            };
            if (price < 0)
                return say("This stall does not offer repairs.");
            Items items(self->data, self->character());
            auto key = std::to_string(slot);
            if ((view != 1 && view != 4) || expected.is_null() || !items.slots(view).contains(key))
                return say("That item cannot be repaired.");
            auto &item = items.slots(view)[key];
            if (!Items::same_state(item, expected))
                return false;
            int maximum = equipment_maximum(self->data, item);
            if (maximum <= 0)
                return say("That item cannot be repaired.");
            if (self->data.catalog[item["Name"].get<std::string>()].value("Unrepairable", 0) != 0)
                return say("This article is unrepairable.");
            if (equipment_durability(self->data, item) >= maximum)
                return say("That item does not need repairing.");
            if (self->character()["Money"].get<int>() < price)
                return say("Not enough money: the repair costs " + std::to_string(price) + " gold.");
            if (std::int64_t(owner->character()["Money"].get<int>()) + price > 2147483647)
                return say(owner->character()["Name"].get<std::string>() + " cannot carry more money.");
            self->character()["Money"] = self->character()["Money"].get<int>() - price;
            owner->character()["Money"] = owner->character()["Money"].get<int>() + price;
            self->set("Money", self->character()["Money"]);
            owner->set("Money", owner->character()["Money"]);
            item["WearLoss"] = 0;
            self->send(self->data.packets.view_item(
                view, slot, Json{{"DFG", maximum}, {"DFGMax", maximum}, {"DFGAlert", 0}}, true));
            self->refresh_stats();
            return true;
        },
        [self, owner, price](bool success) {
            if (!success)
                return;
            self->send(protocol::system_message(owner->character()["Name"].get<std::string>() +
                                                " repaired your equipment for " + std::to_string(price) +
                                                " gold."));
            owner->send(protocol::system_message("You repaired equipment for " +
                                                 self->character()["Name"].get<std::string>() +
                                                 " and earned " + std::to_string(price) + " gold."));
        }};
    if (!transact || !transact(std::move(operation)))
        send(protocol::system_message(data.text("stall.repairFailed", "The repair could not be completed.")));
}
} // namespace vco::game
