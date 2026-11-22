#include "vco/social/guild_engine.hpp"
#include <limits>
namespace vco::social {
void GuildEngine::tenet(const std::string &value) {
    auto guild = require(3, "Only the leader and vice leaders edit the tenet.");
    if (!guild)
        return;
    guild->at("Tenet") = text(value);
    tell(*guild, name() + " changed the guild tenet.");
}
void GuildEngine::close_apply(bool closed) {
    auto guild = require(3, "Only the leader and vice leaders open or close applications.");
    if (!guild)
        return;
    guild->at("ApplyClosed") = closed;
    say(closed ? "The guild no longer accepts applications." : "The guild accepts applications again.");
}
void GuildEngine::duty(const std::string &wanted, int value) {
    auto guild = require(3, "Only the leader and vice leaders appoint positions.");
    if (!guild)
        return;
    auto target = member(*guild, wanted), self = member(*guild, name());
    if (!target) {
        say(wanted + " is not a member of your guild.");
        return;
    }
    int own = self->at("Duty"), previous = target->at("Duty");
    if (value < 0 || value > 3 || target == self || previous >= own || value >= own) {
        say("You can only appoint members below your own position to positions below your own.");
        return;
    }
    if (previous == value)
        return;
    target->at("Duty") = value;
    tell(*guild, target->at("Name").get<std::string>() + " is now " + duty_name(value) + " of the guild.");
}
void GuildEngine::contribution(const std::string &wanted, int amount) {
    auto guild = require(0, "");
    if (!guild)
        return;
    auto target = member(*guild, wanted), self = member(*guild, name());
    if (!target || target == self) {
        say("Select another member of your guild.");
        return;
    }
    int available = self->at("Contribution");
    if (amount <= 0 || amount > available) {
        say("You have " + std::to_string(available) + " contribution to transfer.");
        return;
    }
    auto total = std::int64_t(target->at("Contribution").get<int>()) + amount;
    if (total > std::numeric_limits<int>::max()) {
        say("The contribution transfer exceeds the supported amount.");
        return;
    }
    self->at("Contribution") = available - amount;
    target->at("Contribution") = int(total);
    auto recipient = target->at("Name").get<std::string>();
    say("You transferred " + std::to_string(amount) + " contribution to " + recipient + ".");
    notify(recipient, name() + " transferred " + std::to_string(amount) + " contribution to you.");
}
} // namespace vco::social
