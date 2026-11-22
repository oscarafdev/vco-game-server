#include "vco/game/resource_events.hpp"
#include "vco/game/world.hpp"
#include "zone.hpp"
namespace vco::services::detail {
void Zone::tick() {
    auto interval = std::chrono::milliseconds(data.config.value("TickMilliseconds", 50));
    next_tick += interval;
    // Bound catch-up after an overloaded tick; never run an unbounded burst.
    if (next_tick < game::Clock::now() - interval)
        next_tick = game::Clock::now();
    timer.expires_at(next_tick);
    timer.async_wait([this](std::error_code error) {
        if (error)
            return;
        const auto started = game::Clock::now();
        const auto lag =
            std::max(0.0, std::chrono::duration<double, std::milli>(started - next_tick).count());
        transactions.tick(
            [this](const auto &participants, const std::string &kind, auto complete) {
                Json entries = Json::array();
                for (auto &p : participants)
                    entries.push_back({{"account", p->account},
                                       {"owner", p->lease_owner()},
                                       {"revision", p->revision},
                                       {"document", p->document}});
                storage->request(
                    {{"op", "commitMany"}, {"commandId", game::uuid()}, {"kind", kind}, {"entries", entries}},
                    std::move(complete));
            },
            [this](const auto &account) {
                auto p = std::dynamic_pointer_cast<game::Player>(account);
                if (!p)
                    return;
                refresh_social(p);
                auto output = std::move(p->output);
                p->output.clear();
                emit(p->session, std::move(output));
            });
        directory->tick();
        data.world->tick();
        game::project_resource_events(
            data,
            [this](const Json &node, bool visible) {
                for (auto &[sid, actor] : actors) {
                    (void)sid;
                    if (!actor.player->leaving && !actor.transfer)
                        actor.player->resource_visible(node, visible);
                }
            },
            game::Clock::now());
        for (auto &[sid, actor] : actors) {
            auto p = actor.player;
            if (actor.account_host) {
                actor.account_host->tick();
                if (!actor.account_host->ready()) {
                    if (p->leaving || !p->fault.empty())
                        actor.account_host->disconnect(actor.reservation_coordinator);
                    continue;
                }
            }
            if (!p->fault.empty()) {
                if (!actor.retiring)
                    retire(p, p->fault);
                continue;
            }
            if (actor.transfer) {
                if (!p->busy && !p->transaction_pending) {
                    try {
                        tick_transfer(p, actor.transfer);
                    } catch (const std::exception &error) {
                        retire(p, error.what());
                    }
                }
                continue;
            }
            if (p->busy)
                continue;
            if (p->transaction_pending)
                continue;
            if (game::Clock::now() - p->lease_at > std::chrono::seconds(15)) {
                p->lease_at = game::Clock::now();
                storage->request({{"op", "renew"}, {"account", p->account}, {"owner", p->lease_owner()}},
                                 [this, p](Json r) {
                                     if (!r.value("ok", false))
                                         retire(p, "Account lease renewal failed");
                                 });
            }
            if (p->leaving) {
                p->checkpoint();
                persist(p, [this, p](Json result) {
                    if (!result.value("ok", false)) {
                        retire(p, "Leave persistence failed: " + result.dump());
                        return;
                    }
                    retire(p);
                });
                continue;
            }
            // Copy account data only for commands that may mutate it, never for idle ticks.
            std::optional<Json> before;
            if (!p->commands.empty())
                before = p->document;
            try {
                while (!actor.social_events.empty()) {
                    auto event = std::move(actor.social_events.front());
                    actor.social_events.pop_front();
                    p->apply_social(event);
                }
                bool moving =
                    p->motion.x != p->motion.destination_x || p->motion.z != p->motion.destination_z;
                p->tick_movement();
                p->tick_travel();
                if (actor.transfer)
                    continue;
                auto at = p->motion.now();
                if (moving && p->route.empty() && at.x == p->motion.destination_x &&
                    at.z == p->motion.destination_z) {
                    p->motion.x = at.x;
                    p->motion.z = at.z;
                    p->checkpoint();
                }
                p->tick_interaction();
                p->tick_second();
                p->tick_tutorial();
                p->tick_work();
                if (!p->commands.empty()) {
                    auto packet = std::move(p->commands.front());
                    p->commands.pop_front();
                    p->handle(packet);
                    p->quest_state();
                }
            } catch (const std::exception &e) {
                retire(p, std::string("Rejected command: ") + e.what());
                continue;
            }
            if (actor.transfer)
                continue;
            auto output = std::move(p->output);
            p->output.clear();
            if (p->dirty || (before && p->document != *before)) {
                persist(p, [this, p, output = std::move(output)](Json result) {
                    if (result.value("ok", false))
                        emit(p->session, output);
                    else
                        retire(p, "Commit rejected: " + result.dump());
                });
            } else
                emit(sid, std::move(output));
        }
        tick_metrics.record(std::chrono::duration<double, std::milli>(game::Clock::now() - started).count(),
                            lag, data.config.value("TickMilliseconds", 50));
        if (draining && actors.empty() && joining == 0 && directory->idle()) {
            log("zone", "All actors checkpointed and released");
            if (drained)
                std::exchange(drained, {})();
        } else
            tick();
    });
}
} // namespace vco::services::detail
