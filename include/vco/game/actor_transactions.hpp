#pragma once
#include "vco/game/account_actor.hpp"
#include <deque>
#include <functional>
#include <memory>
namespace vco::game {
struct ActorOperation {
    std::vector<std::shared_ptr<AccountActor>> participants;
    std::string kind;
    // Runs only while all participants are reserved and idle. False means validation refused.
    std::function<bool()> prepare;
    std::function<void(bool)> complete;
};
class ActorTransactions {
    std::deque<ActorOperation> pending_;

  public:
    using Persist = std::function<void(const std::vector<std::shared_ptr<AccountActor>> &,
                                       const std::string &, std::function<void(Json)>)>;
    using Publish = std::function<void(const std::shared_ptr<AccountActor> &)>;
    bool enqueue(ActorOperation operation);
    void tick(const Persist &persist, const Publish &publish);
};
} // namespace vco::game
