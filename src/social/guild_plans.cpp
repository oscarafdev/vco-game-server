#include "vco/social/guild_service.hpp"
namespace vco::social {
bool GuildService::handle(const std::string &session, const Json &input, const std::string &coordinator,
                          game::ActorHost::Reply reply) {
    auto op = input.at("op").get<std::string>();
    if (op == "guild-finish") {
        if (!plan_ || plan_->coordinator != coordinator || plan_->owner != input.at("owner")) {
            reply({{"ok", false}, {"error", "Guild plan is no longer reserved"}});
            return true;
        }
        auto self = shared_from_this();
        host_->finish(coordinator, plan_->owner, [self, reply = std::move(reply)](Json result) {
            result["committed"] = self->plan_ && self->plan_->document == self->host_->document();
            self->plan_.reset();
            reply(std::move(result));
        });
        return true;
    }
    if (op != "guild-command" && op != "guild-option")
        return false;
    if (closing_ || !host_->ready() || !state_->member(session)) {
        reply({{"ok", false}, {"error", "Guild service is busy"}});
        return true;
    }
    if (op == "guild-option")
        option(session, input, std::move(reply));
    else
        command(session, input, coordinator, std::move(reply));
    return true;
}
void GuildService::command(const std::string &session, const Json &input, const std::string &coordinator,
                           game::ActorHost::Reply reply) {
    auto words = input.at("words").get<std::vector<std::string>>();
    if (!words.empty() && (words[0] == "c6" || words[0] == "c7" || words[0] == "c8" || words[0] == "c9")) {
        chat(session, words);
        reply({{"ok", true}});
        return;
    }
    auto document = host_->document(), current = context(session, input);
    auto result = GuildEngine(document, contracts_, current).execute(words);
    if (!result.handled) {
        reply({{"ok", false}, {"error", "Unknown guild command"}});
        return;
    }
    if (document == host_->document()) {
        messages(result);
        reply({{"ok", true}});
        return;
    }
    auto self = shared_from_this();
    host_->reserve(coordinator, [self, session, input, words = std::move(words), coordinator,
                                 reply = std::move(reply)](Json reservation) mutable {
        if (!reservation.value("ok", false)) {
            reply(std::move(reservation));
            return;
        }
        auto owner = reservation.at("owner").get<std::string>();
        if (!self->state_->member(session) || self->closing_) {
            self->host_->finish(coordinator, owner, [reply](Json) {
                reply({{"ok", false}, {"error", "Guild sender left"}});
            });
            return;
        }
        auto document = reservation.at("document"), ctx = self->context(session, input);
        auto outcome = GuildEngine(document, self->contracts_, ctx).execute(words);
        if (document == reservation.at("document")) {
            self->host_->finish(coordinator, owner, [self, outcome, reply](Json) {
                self->messages(outcome);
                reply({{"ok", true}});
            });
            return;
        }
        self->plan_ = Plan{coordinator, owner, document, outcome, false};
        reservation["document"] = std::move(document);
        reply({{"ok", true},
               {"actor", reservation},
               {"fee", outcome.fee},
               {"consumeFounding", outcome.consume_founding}});
    });
}
} // namespace vco::social
