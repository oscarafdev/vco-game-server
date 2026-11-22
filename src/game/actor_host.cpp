#include "vco/game/actor_host.hpp"
#include "vco/game/data.hpp"
#include <utility>
namespace vco::game {
void ActorHost::start(Reply complete) {
    if (phase_ != Phase::Dormant) {
        complete({{"ok", false}, {"error", "Actor host already started"}});
        return;
    }
    phase_ = Phase::Starting;
    started_ = std::move(complete);
    actor_->session = "host/" + uuid();
    auto weak = weak_from_this();
    issue({{"op", "claim"}, {"account", actor_->account}, {"owner", actor_->lease_owner()}}, [weak](Json) {
        auto self = weak.lock();
        if (!self)
            return;
        self->issue({{"op", "handoff"},
                     {"account", self->actor_->account},
                     {"previousOwner", self->actor_->lease_owner()},
                     {"owner", "host/" + uuid()}},
                    [weak](Json result) {
                        auto self = weak.lock();
                        if (!self)
                            return;
                        self->load(result);
                        self->phase_ = Phase::Ready;
                        auto done = std::move(self->started_);
                        done(self->snapshot());
                        if (self->closing_ && self->phase_ == Phase::Ready && self->pending_.is_null())
                            self->release();
                    });
    });
}
void ActorHost::reserve(const std::string &coordinator, Reply complete) {
    if (!ready() || coordinator.empty()) {
        complete({{"ok", false}, {"error", "Actor host is busy"}});
        return;
    }
    phase_ = Phase::Reserving;
    coordinator_ = coordinator;
    reserved_ = std::move(complete);
    abandoned_ = false;
    auto weak = weak_from_this();
    issue({{"op", "handoff"},
           {"account", actor_->account},
           {"previousOwner", actor_->lease_owner()},
           {"owner", "reservation/" + uuid()}},
          [weak](Json result) {
              auto self = weak.lock();
              if (!self)
                  return;
              self->load(result);
              self->phase_ = Phase::Reserved;
              self->reserved_at_ = std::chrono::steady_clock::now();
              auto done = std::move(self->reserved_);
              if (self->abandoned_ || self->closing_) {
                  done({{"ok", false}, {"error", "Coordinator left before reservation completed"}});
                  self->recover();
              } else
                  done(self->snapshot());
          });
}
void ActorHost::finish(const std::string &coordinator, const std::string &token, Reply complete) {
    if (phase_ != Phase::Reserved || coordinator_ != coordinator || actor_->lease_owner() != token) {
        complete({{"ok", false}, {"error", "Actor reservation is no longer current"}});
        return;
    }
    finished_ = std::move(complete);
    recover();
}
void ActorHost::recover() {
    phase_ = Phase::Recovering;
    auto before = actor_->document;
    auto weak = weak_from_this();
    issue({{"op", "handoff"},
           {"account", actor_->account},
           {"previousOwner", actor_->lease_owner()},
           {"owner", "host/" + uuid()}},
          [weak, before = std::move(before)](Json result) {
              auto self = weak.lock();
              if (!self)
                  return;
              self->load(result);
              self->coordinator_.clear();
              self->phase_ = Phase::Ready;
              if (before != self->actor_->document && self->changed)
                  self->changed(before, self->actor_->document);
              if (self->recovered)
                  self->recovered();
              if (auto done = std::exchange(self->finished_, {}))
                  done(self->snapshot());
              if (self->closing_ && self->phase_ == Phase::Ready && self->pending_.is_null())
                  self->release();
          });
}
void ActorHost::disconnect(const std::string &coordinator) {
    if (coordinator != coordinator_)
        return;
    if (phase_ == Phase::Reserving)
        abandoned_ = true;
    else if (phase_ == Phase::Reserved)
        recover();
}
void ActorHost::shutdown(Reply complete) {
    if (closing_) {
        complete({{"ok", false}, {"error", "Actor host is already draining"}});
        return;
    }
    closing_ = true;
    closed_ = std::move(complete);
    if (phase_ == Phase::Stopped || phase_ == Phase::Dormant) {
        phase_ = Phase::Stopped;
        std::exchange(closed_, {})({{"ok", true}});
    } else if (phase_ == Phase::Reserved)
        recover();
    else if (phase_ == Phase::Ready && pending_.is_null())
        release();
}
void ActorHost::release() {
    if (phase_ == Phase::Releasing || phase_ == Phase::Stopped)
        return;
    phase_ = Phase::Releasing;
    auto weak = weak_from_this();
    issue({{"op", "release"}, {"account", actor_->account}, {"owner", actor_->lease_owner()}}, [weak](Json) {
        auto self = weak.lock();
        if (!self)
            return;
        self->phase_ = Phase::Stopped;
        if (auto done = std::exchange(self->closed_, {}))
            done({{"ok", true}});
    });
}
} // namespace vco::game
