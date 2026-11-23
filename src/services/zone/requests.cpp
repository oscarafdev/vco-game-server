#include "zone.hpp"
namespace vco::services::detail {
void Zone::handle(Json message, runtime::Reply reply, std::shared_ptr<runtime::Peer> peer) {
    std::string sid = message.at("session"), op = message.at("op");
    bind_gateway(peer);
    if (op == "metrics") {
        std::size_t inputs = 0, busy = 0, delegated = 0;
        for (auto &[id, actor] : actors) {
            (void)id;
            inputs += actor.player->commands.size();
            busy += actor.player->busy;
            delegated += actor.player->delegated;
        }
        reply({{"ok", true},
               {"Zone", routes.current().id},
               {"TickMilliseconds", data.config.value("TickMilliseconds", 50)},
               {"Actors", actors.size()},
               {"QueuedInputs", inputs},
               {"BusyActors", busy},
               {"DelegatedActors", delegated},
               {"PendingEntries", joining},
               {"Draining", draining},
               {"Timing", tick_metrics.snapshot()}});
        return;
    }
    if (op == "reserve-account") {
        reserve_account(std::move(message), peer, std::move(reply));
        return;
    }
    if (op == "finish-account") {
        finish_account(std::move(message), peer, std::move(reply));
        return;
    }
    if (op == "join") {
        join(sid, message.at("enter"), peer, std::move(reply));
        return;
    }
    if (op == "release-entry") {
        storage->request(
            {{"op", "release"}, {"account", message.at("account")}, {"owner", message.at("owner")}},
            std::move(reply));
        return;
    }
    auto found = actors.find(sid);
    if (found == actors.end()) {
        auto pending = pending_entries.find(sid);
        if (op == "leave" && pending != pending_entries.end() && pending->second->gateway.lock() == peer)
            pending->second->cancelled = true;
        reply({{"ok", op == "leave"}});
        return;
    }
    auto p = found->second.player;
    if (found->second.gateway.lock() != peer) {
        reply({{"ok", false}, {"error", "World session belongs to another gateway transport"}});
        return;
    }
    if (op == "leave") {
        if (found->second.transfer)
            found->second.transfer->cancelled = true;
        p->leaving = true;
        reply({{"ok", true}});
        return;
    }
    if (op == "detach-transfer") {
        reply(detach_transfer(found->second, message.at("id")));
        return;
    }
    if (op == "complete-transfer") {
        auto transfer = found->second.transfer;
        if (!transfer || transfer->id != message.at("id") ||
            transfer->phase != SceneTransfer::Phase::Detached) {
            reply({{"ok", false}});
            return;
        }
        retire(p);
        reply({{"ok", true}});
        return;
    }
    if (op == "packet") {
        if (found->second.transfer && found->second.transfer->phase == SceneTransfer::Phase::Detached) {
            reply({{"ok", true}, {"resubmit", true}});
            return;
        }
        if ((p->leaving && !found->second.transfer) || p->commands.size() >= 256) {
            reply({{"ok", false}, {"error", "Actor mailbox full"}});
            return;
        }
        p->commands.push_back(bytes(message.at("body")));
        reply({{"ok", true}});
        return;
    }
    data.diagnostics.record("rpc", op, "unhandled", {{"Session", sid}});
    reply({{"ok", false}});
}
} // namespace vco::services::detail
