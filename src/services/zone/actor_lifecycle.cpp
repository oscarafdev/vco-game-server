#include "vco/game/world.hpp"
#include "zone.hpp"
namespace vco::services::detail {
void Zone::bind_gateway(const std::shared_ptr<runtime::Peer> &peer) {
    if (coordinators.contains(peer.get()))
        return;
    auto owner = "zone-peer/" + game::uuid();
    coordinators.emplace(peer.get(), owner);
    peer->disconnected = [this, weak = std::weak_ptr<runtime::Peer>(peer), owner] {
        auto disconnected = weak.lock();
        for (auto &[sid, actor] : actors) {
            (void)sid;
            if (actor.account_host)
                actor.account_host->disconnect(owner);
            if (actor.gateway.lock() == disconnected) {
                if (actor.transfer)
                    actor.transfer->cancelled = true;
                actor.player->leaving = true;
                actor.player->commands.clear();
            }
        }
        if (disconnected)
            coordinators.erase(disconnected.get());
    };
}
void Zone::refresh_social(const std::shared_ptr<game::Player> &p, bool force) {
    auto found = actors.find(p->session);
    if (found == actors.end() || p->leaving || !p->fault.empty())
        return;
    auto profile = p->social_profile();
    profile["Account"] = p->account;
    profile["Zone"] = routes.current().id;
    if (!force && profile == found->second.social_snapshot)
        return;
    found->second.social_snapshot = profile;
    social->request({{"op", "join"}, {"session", p->session}, {"profile", std::move(profile)}}, [](Json) {});
}
void Zone::shutdown(std::function<void()> complete) {
    draining = true;
    directory->shutdown();
    drained = std::move(complete);
    for (auto &[sid, actor] : actors) {
        (void)sid;
        actor.player->leaving = true;
        if (actor.account_host)
            actor.account_host->disconnect(actor.reservation_coordinator);
    }
}
void Zone::retire(std::shared_ptr<game::Player> p, const std::string &reason) {
    auto current = actors.find(p->session);
    if (current != actors.end() && current->second.player == p && current->second.account_host &&
        !current->second.account_host->ready()) {
        p->leaving = true;
        p->commands.clear();
        p->fault = reason.empty() ? "Actor left during account delegation" : reason;
        current->second.account_host->disconnect(current->second.reservation_coordinator);
        return;
    }
    p->leaving = true;
    p->busy = true;
    p->commands.clear();
    p->output.clear();
    if (!reason.empty())
        log("zone", "Actor closed; uncommitted state discarded: " + reason);
    asio::post(io, [this, p] {
        auto found = actors.find(p->session);
        if (found == actors.end() || found->second.player != p || found->second.retiring)
            return;
        found->second.retiring = true;
        if (auto gateway = found->second.gateway.lock())
            gateway->send({{"session", p->session}, {"disconnect", true}});
        social->request({{"op", "leave"}, {"session", p->session}}, [](Json) {});
        data.world->leave(p->session);
        storage->request({{"op", "release"}, {"account", p->account}, {"owner", p->lease_owner()}},
                         [this, p](Json result) {
                             if (!result.value("ok", false))
                                 log("zone", "Lease release failed: " + result.dump());
                             actors.erase(p->session);
                         });
    });
}
void Zone::emit(const std::string &sid, std::vector<Bytes> packets) {
    auto found = actors.find(sid);
    if (found == actors.end())
        return;
    if (auto peer = found->second.gateway.lock()) {
        Json event = {{"session", sid}, {"packets", Json::array()}};
        for (auto &packet : packets)
            event["packets"].push_back(Json::binary(packet));
        if (!packets.empty())
            peer->send(std::move(event));
    }
}
void Zone::persist(std::shared_ptr<game::Player> p, runtime::Reply callback) {
    p->busy = true;
    storage->request({{"op", "commit"},
                      {"owner", p->lease_owner()},
                      {"account", p->account},
                      {"revision", p->revision},
                      {"document", p->document},
                      {"kind", "world-command"},
                      {"commandId", p->session + ":" + std::to_string(p->revision + 1)}},
                     [this, p, callback = std::move(callback)](Json result) {
                         p->busy = false;
                         if (result.value("ok", false)) {
                             p->revision = result["revision"];
                             p->dirty = false;
                             refresh_social(p);
                         }
                         callback(std::move(result));
                     });
}
} // namespace vco::services::detail
