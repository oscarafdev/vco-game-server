#include "vco/game/actor_transactions.hpp"
#include <algorithm>
#include <set>
#include <utility>
namespace vco::game {
namespace {
bool finish(ActorOperation &operation, bool success) {
    try {
        if (operation.complete)
            operation.complete(success);
    } catch (const std::exception &error) {
        for (auto &p : operation.participants)
            p->fault = error.what();
        return false;
    }
    return success;
}
} // namespace
bool ActorTransactions::enqueue(ActorOperation operation) {
    if (operation.participants.empty() || operation.participants.size() > 32 || pending_.size() >= 128 ||
        !operation.prepare)
        return false;
    std::set<std::string> accounts;
    for (auto &player : operation.participants)
        if (!player || player->leaving || player->delegated || !player->fault.empty() ||
            player->transaction_pending || !accounts.insert(player->account).second)
            return false;
    for (auto &player : operation.participants)
        player->transaction_pending = true;
    pending_.push_back(std::move(operation));
    return true;
}
void ActorTransactions::tick(const Persist &persist, const Publish &publish) {
    auto waiting = pending_.size();
    for (std::size_t i = 0; i < waiting; ++i) {
        auto operation = std::move(pending_.front());
        pending_.pop_front();
        auto &participants = operation.participants;
        bool gone = std::any_of(participants.begin(), participants.end(),
                                [](auto &p) { return p->leaving || !p->fault.empty(); });
        bool busy = std::any_of(participants.begin(), participants.end(), [](auto &p) { return p->busy; });
        if (!gone && busy) {
            pending_.push_back(std::move(operation));
            continue;
        }
        if (gone) {
            for (auto &p : operation.participants)
                p->transaction_pending = false;
            finish(operation, false);
            continue;
        }
        bool prepared = false;
        try {
            prepared = operation.prepare();
        } catch (const std::exception &error) {
            for (auto &p : operation.participants)
                p->fault = error.what();
        }
        if (!prepared) {
            for (auto &p : operation.participants)
                p->transaction_pending = false;
            finish(operation, false);
            continue;
        }
        try {
            for (auto &p : operation.participants) {
                p->checkpoint();
                p->busy = true;
            }
        } catch (const std::exception &error) {
            for (auto &p : operation.participants) {
                p->fault = error.what();
                p->busy = false;
                p->transaction_pending = false;
            }
            finish(operation, false);
            continue;
        }
        // Capture the callback separately: argument evaluation must not move participants before persist
        // reads them.
        auto group = operation.participants;
        auto kind = operation.kind;
        auto settled = std::make_shared<bool>(false);
        auto reply = [operation = std::move(operation), publish, settled](Json result) mutable {
            if (std::exchange(*settled, true))
                return;
            bool success = result.is_object() && result.contains("ok") && result["ok"].is_boolean() &&
                           result["ok"].get<bool>() && result.contains("revisions") &&
                           result["revisions"].is_object();
            for (auto &p : operation.participants) {
                if (success) {
                    auto revision = result["revisions"].find(p->account);
                    if (revision == result["revisions"].end() || !revision->is_number_integer() ||
                        revision->get<std::int64_t>() != p->revision + 1)
                        success = false;
                }
            }
            for (auto &p : operation.participants) {
                p->busy = false;
                p->transaction_pending = false;
                if (success) {
                    p->revision = result["revisions"][p->account];
                    p->dirty = false;
                } else
                    p->fault = "Atomic account commit failed or its outcome is unknown";
            }
            if (finish(operation, success))
                for (auto &p : operation.participants)
                    publish(p);
        };
        try {
            persist(group, kind, reply);
        } catch (const std::exception &error) {
            reply(Json{{"ok", false}, {"error", error.what()}});
        }
    }
}
} // namespace vco::game
