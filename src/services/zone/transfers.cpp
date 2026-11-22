#include "vco/game/player_transfer.hpp"
#include "vco/game/scene_arrival.hpp"
#include "vco/game/world.hpp"
#include "zone.hpp"
#include <cmath>
namespace vco::services::detail {
bool Zone::current_transfer(const std::shared_ptr<game::Player> &p,
                            const std::shared_ptr<SceneTransfer> &transfer) const {
    auto it = actors.find(p->session);
    return it != actors.end() && it->second.player == p && !it->second.retiring &&
           it->second.transfer == transfer;
}
bool Zone::request_transfer(const std::shared_ptr<game::Player> &p, int scene, game::Vec3 position) {
    auto target = routes.owner(scene);
    if (target == routes.current().id)
        return false;
    auto it = actors.find(p->session);
    if (it == actors.end() || it->second.player != p || p->leaving || !p->fault.empty() || draining)
        return true;
    auto transfer = std::make_shared<SceneTransfer>();
    transfer->id = game::uuid();
    transfer->zone = target;
    transfer->scene = scene;
    transfer->position = position;
    it->second.transfer = std::move(transfer);
    p->leaving = true;
    return true;
}
void Zone::tick_transfer(const std::shared_ptr<game::Player> &p,
                         const std::shared_ptr<SceneTransfer> &transfer) {
    if (!current_transfer(p, transfer))
        return;
    if (transfer->cancelled || draining || game::Clock::now() >= transfer->expires) {
        retire(p, transfer->cancelled ? "Client left during world-zone transfer"
                                      : "World-zone transfer expired");
        return;
    }
    if (transfer->phase == SceneTransfer::Phase::Requested) {
        p->prepare_scene_departure();
        auto arrival = game::resolve_scene_arrival(data, transfer->scene, transfer->position, p->force_land);
        auto round = [](float value) { return std::nearbyint(value * 100) / 100; };
        p->character()["Scene"] = transfer->scene;
        p->character()["Position"] = {round(arrival.position.x), round(arrival.position.y),
                                      round(arrival.position.z)};
        p->dirty = true;
        transfer->image = game::capture_player_transfer(*p);
        transfer->phase = SceneTransfer::Phase::Saving;
        persist(p, [this, p, transfer](Json result) {
            if (!current_transfer(p, transfer))
                return;
            if (!result.value("ok", false)) {
                retire(p, "World-zone destination checkpoint failed");
                return;
            }
            transfer->phase = SceneTransfer::Phase::WaitingSocial;
        });
        return;
    }
    if (transfer->phase != SceneTransfer::Phase::WaitingSocial || game::Clock::now() < transfer->retry)
        return;
    transfer->phase = SceneTransfer::Phase::PreparingSocial;
    social->request({{"op", "prepare-handoff"}, {"session", p->session}}, [this, p, transfer](Json result) {
        if (!current_transfer(p, transfer))
            return;
        if (!result.value("ok", false)) {
            transfer->phase = SceneTransfer::Phase::WaitingSocial;
            transfer->retry = game::Clock::now() + std::chrono::milliseconds(50);
            return;
        }
        transfer->social_ticket = result.at("ticket");
        transfer->phase = SceneTransfer::Phase::Ready;
        auto found = actors.find(p->session);
        auto gateway = found->second.gateway.lock();
        if (!gateway || !gateway->is_open()) {
            transfer->cancelled = true;
            return;
        }
        Json pending_social = Json::array();
        for (auto &event : found->second.social_events)
            pending_social.push_back(std::move(event));
        found->second.social_events.clear();
        gateway->send({{"session", p->session},
                       {"migrate",
                        {{"id", transfer->id},
                         {"zone", transfer->zone},
                         {"enter",
                          {{"account", p->account},
                           {"slot", p->slot},
                           {"previousOwner", p->lease_owner()},
                           {"transfer", transfer->image},
                           {"transferId", transfer->id},
                           {"socialTicket", transfer->social_ticket},
                           {"socialEvents", std::move(pending_social)}}}}}});
    });
}
Json Zone::detach_transfer(Actor &actor, const std::string &id) {
    auto transfer = actor.transfer;
    auto p = actor.player;
    if (!transfer || transfer->id != id || transfer->cancelled)
        return {{"ok", false}, {"error", "World-zone transfer is no longer current"}};
    if (transfer->phase == SceneTransfer::Phase::Detached)
        return transfer->detached;
    if (transfer->phase != SceneTransfer::Phase::Ready || p->busy || p->transaction_pending)
        return {{"ok", false}, {"error", "World-zone transfer is not ready"}};
    data.world->leave(p->session, false);
    Json response = {{"ok", true}, {"packets", Json::array()}, {"commands", Json::array()}};
    for (auto &packet : p->output)
        response["packets"].push_back(Json::binary(packet));
    p->output.clear();
    for (auto &packet : p->commands)
        response["commands"].push_back(Json::binary(packet));
    p->commands.clear();
    transfer->detached = std::move(response);
    transfer->phase = SceneTransfer::Phase::Detached;
    return transfer->detached;
}
} // namespace vco::services::detail
