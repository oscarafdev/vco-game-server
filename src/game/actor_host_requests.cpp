#include "vco/game/actor_host.hpp"
#include <utility>
namespace vco::game {
ActorHost::ActorHost(std::string account, Json defaults, Request request)
    : defaults_(std::move(defaults)), request_(std::move(request)) {
    if (account.empty() || !defaults_.is_object() || !defaults_.contains("Characters") ||
        !defaults_["Characters"].is_array() || !request_)
        throw std::invalid_argument(
            "A hosted actor requires an account, document defaults and storage transport");
    actor_->account = std::move(account);
    actor_->document = defaults_;
}
ActorHost::ActorHost(std::shared_ptr<AccountActor> actor, Request request)
    : actor_(std::move(actor)), defaults_(Json::object()), request_(std::move(request)),
      phase_(Phase::Ready) {
    if (!actor_ || actor_->account.empty() || actor_->lease_owner().empty() || actor_->revision < 0 ||
        !actor_->document.is_object() || !actor_->document.contains("Characters") ||
        !actor_->document["Characters"].is_array() || !request_)
        throw std::invalid_argument("An attached host requires a loaded account and confirmed writer token");
}
void ActorHost::issue(Json command, Reply complete) {
    if (!pending_.is_null())
        throw std::logic_error("Overlapping hosted actor storage transitions");
    pending_ = std::move(command);
    pending_complete_ = std::move(complete);
    attempt();
}
void ActorHost::attempt() {
    if (in_flight_ || pending_.is_null())
        return;
    in_flight_ = true;
    attempted_ = std::chrono::steady_clock::now();
    auto self = shared_from_this();
    auto settled = std::make_shared<bool>(false);
    auto complete = [self, settled](Json result) {
        if (std::exchange(*settled, true))
            return;
        self->in_flight_ = false;
        bool ok = result.is_object() && result.contains("ok") && result["ok"].is_boolean() &&
                  result["ok"].get<bool>();
        if (ok && self->pending_["op"] == "handoff")
            ok = result.contains("revision") && result["revision"].is_number_integer() &&
                 result["revision"].get<std::int64_t>() >= 0 && result.contains("document") &&
                 result["document"].is_object() && result["document"].contains("Characters") &&
                 result["document"]["Characters"].is_array() && result.contains("owner") &&
                 result["owner"].is_string() && result["owner"] == self->pending_["owner"];
        if (!ok) {
            self->fault_ = "Hosted actor storage transition is unconfirmed";
            return; // Retry only this idempotent transition; no gameplay command is replayed.
        }
        self->fault_.clear();
        auto done = std::move(self->pending_complete_);
        self->pending_ = nullptr;
        done(std::move(result));
    };
    try {
        request_(pending_, complete);
    } catch (const std::exception &) {
        if (*settled)
            throw; // A caller callback failure is not a failed storage dispatch.
        complete(Json{{"ok", false}});
    }
}
void ActorHost::load(const Json &result) {
    actor_->lease_token = result.at("owner");
    actor_->revision = result.at("revision");
    actor_->document = result.at("document");
    for (auto &[key, value] : defaults_.items())
        if (!actor_->document.contains(key))
            actor_->document[key] = value;
    actor_->lease_at = std::chrono::steady_clock::now();
}
Json ActorHost::snapshot() const {
    return {{"ok", true},
            {"account", actor_->account},
            {"owner", actor_->lease_owner()},
            {"revision", actor_->revision},
            {"document", actor_->document}};
}
bool ActorHost::ready() const {
    return phase_ == Phase::Ready && pending_.is_null() && !closing_;
}
bool ActorHost::stopped() const {
    return phase_ == Phase::Stopped;
}
void ActorHost::tick(Time now) {
    if (!pending_.is_null()) {
        if (!in_flight_ && now - attempted_ >= std::chrono::seconds(1))
            attempt();
        return;
    }
    if (phase_ == Phase::Reserved && now - reserved_at_ >= std::chrono::seconds(30)) {
        recover();
        return;
    }
    if (phase_ == Phase::Ready && now - actor_->lease_at >= std::chrono::seconds(15)) {
        auto weak = weak_from_this();
        issue({{"op", "renew"}, {"account", actor_->account}, {"owner", actor_->lease_owner()}},
              [weak](Json) {
                  auto self = weak.lock();
                  if (!self)
                      return;
                  self->actor_->lease_at = std::chrono::steady_clock::now();
                  if (self->closing_)
                      self->release();
              });
    }
}
} // namespace vco::game
