#pragma once
#include "vco/common.hpp"
#include <chrono>
#include <functional>
#include <memory>
#include <optional>
namespace vco::game {
// Account ownership and transaction state are independent of an avatar's presence in a scene.
struct AccountActor {
    std::string session, account, fault;
    // Transport identity survives a zone change; its durable writer token must not.
    std::string lease_token;
    const std::string &lease_owner() const {
        return lease_token.empty() ? session : lease_token;
    }
    std::int64_t revision = 0;
    Json document;
    bool busy = false, leaving = false, dirty = false, transaction_pending = false;
    // A world actor lent to another coordinator must not join a competing local transaction.
    bool delegated = false;
    std::chrono::steady_clock::time_point lease_at = std::chrono::steady_clock::now();
    virtual ~AccountActor() = default;
    virtual std::optional<int> active_character() const {
        return std::nullopt;
    }
    virtual void send(Bytes) {}
    virtual void checkpoint() {
        dirty = true;
    }
};
struct CharacterAddress {
    std::shared_ptr<AccountActor> actor;
    int slot = 0;
    Json &character() const {
        return actor->document.at("Characters").at(slot);
    }
};
using CharactersResolved = std::function<void(std::vector<CharacterAddress>, std::string)>;
} // namespace vco::game
