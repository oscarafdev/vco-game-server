#pragma once
#include "vco/game/account_actor.hpp"
namespace vco::game {
// A single writer may delegate a durable document to another process for commitMany.
// Recovery fences that coordinator before loading, so an ambiguous reply never needs replay.
class ActorHost : public std::enable_shared_from_this<ActorHost> {
  public:
    using Reply = std::function<void(Json)>;
    using Request = std::function<void(Json, Reply)>;
    using Time = std::chrono::steady_clock::time_point;
    ActorHost(std::string account, Json defaults, Request request);
    // Attach to an already loaded world actor; callers pause it until recovery completes.
    ActorHost(std::shared_ptr<AccountActor> actor, Request request);
    void start(Reply complete);
    void reserve(const std::string &coordinator, Reply complete);
    void finish(const std::string &coordinator, const std::string &token, Reply complete);
    void disconnect(const std::string &coordinator);
    void tick(Time now = std::chrono::steady_clock::now());
    void shutdown(Reply complete);
    bool ready() const;
    bool stopped() const;
    const Json &document() const {
        return actor_->document;
    }
    const std::string &fault() const {
        return fault_;
    }
    std::function<void(const Json &, const Json &)> changed;
    std::function<void()> recovered;

  private:
    enum class Phase { Dormant, Starting, Ready, Reserving, Reserved, Recovering, Releasing, Stopped };
    std::shared_ptr<AccountActor> actor_ = std::make_shared<AccountActor>();
    std::string fault_;
    Json defaults_, pending_;
    Request request_;
    Reply pending_complete_, started_, reserved_, finished_, closed_;
    std::string coordinator_;
    Phase phase_ = Phase::Dormant;
    bool in_flight_ = false, closing_ = false, abandoned_ = false;
    Time attempted_{}, reserved_at_{};
    void issue(Json command, Reply complete);
    void attempt();
    void load(const Json &result);
    void recover();
    void release();
    Json snapshot() const;
};
} // namespace vco::game
