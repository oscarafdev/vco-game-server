#include "zone.hpp"
namespace vco::services::detail {
namespace {
void project_account(game::Player &p, const Json &before, const Json &after) {
    const auto &old = before.at("Characters").at(p.slot), &current = after.at("Characters").at(p.slot);
    p.sync_inventory(old);
    if (old.at("Money") != current.at("Money"))
        p.set("Money", current.at("Money"));
    if (old.at("Letters") != current.at("Letters"))
        p.announce_letters();
    if (old.at("Parcels") != current.at("Parcels")) {
        p.send_parcels();
        p.send(protocol::script("HaveRecvItem"));
    }
}
} // namespace
void Zone::reserve_account(Json command, const std::shared_ptr<runtime::Peer> &peer, runtime::Reply reply) {
    std::string account = command.at("account");
    auto found = std::find_if(actors.begin(), actors.end(),
                              [&](auto &entry) { return entry.second.player->account == account; });
    if (draining || found == actors.end()) {
        reply({{"ok", false}, {"error", "Online account unavailable"}});
        return;
    }
    auto &actor = found->second;
    auto p = actor.player;
    if (p->leaving || p->busy || p->transaction_pending || !p->fault.empty() || actor.transfer ||
        (actor.account_host && !actor.account_host->ready())) {
        reply({{"ok", false}, {"error", "Online account busy"}});
        return;
    }
    auto coordinator = coordinators.at(peer.get());
    p->checkpoint();
    p->delegated = true;
    persist(p, [this, p, peer, coordinator, reply](Json saved) {
        if (!saved.value("ok", false))
            p->fault = "Online account reservation checkpoint failed";
        if (!saved.value("ok", false) || !peer->is_open() || p->leaving || !p->fault.empty()) {
            p->delegated = false;
            reply({{"ok", false}, {"error", "Online account reservation interrupted"}});
            return;
        }
        auto &actor = actors.at(p->session);
        if (!actor.account_host) {
            actor.account_host =
                std::make_shared<game::ActorHost>(p, [target = storage](Json message, auto complete) {
                    target->request(std::move(message), std::move(complete));
                });
            actor.account_host->changed = [weak = std::weak_ptr<game::Player>(p)](const Json &before,
                                                                                  const Json &after) {
                if (auto player = weak.lock()) {
                    try {
                        project_account(*player, before, after);
                    } catch (const std::exception &error) {
                        player->fault = error.what();
                    }
                }
            };
            actor.account_host->recovered = [weak = std::weak_ptr<game::Player>(p)] {
                if (auto player = weak.lock()) {
                    player->busy = false;
                    player->delegated = false;
                }
            };
        }
        if (!actor.account_host->ready()) {
            p->delegated = false;
            reply({{"ok", false}, {"error", "Online account host busy"}});
            return;
        }
        actor.reservation_coordinator = coordinator;
        p->busy = true;
        actor.account_host->reserve(coordinator, [p, reply](Json result) {
            if (result.value("ok", false)) {
                result["activeSlot"] = p->slot;
                result["session"] = p->session;
            }
            reply(std::move(result));
        });
    });
}
void Zone::finish_account(Json command, const std::shared_ptr<runtime::Peer> &peer, runtime::Reply reply) {
    std::string account = command.at("account");
    auto found = std::find_if(actors.begin(), actors.end(),
                              [&](auto &entry) { return entry.second.player->account == account; });
    if (found == actors.end() || !found->second.account_host) {
        reply({{"ok", false}, {"error", "Online reservation unavailable"}});
        return;
    }
    auto notifications = command.value("notifications", Json::array());
    if (!notifications.is_array() || notifications.size() > 256) {
        reply({{"ok", false}, {"error", "Too many account notifications"}});
        return;
    }
    std::vector<Bytes> packets;
    std::size_t total = 0;
    for (auto &item : notifications) {
        auto packet = bytes(item);
        total += packet.size();
        if (total > 4 * 1024 * 1024)
            throw std::length_error("Account notifications too large");
        packets.push_back(std::move(packet));
    }
    auto p = found->second.player;
    found->second.account_host->finish(coordinators.at(peer.get()), command.at("owner"),
                                       [p, packets = std::move(packets), reply](Json result) {
                                           if (result.value("ok", false) && !p->leaving && p->fault.empty())
                                               for (auto &packet : packets)
                                                   p->send(packet);
                                           reply(std::move(result));
                                       });
}
void Zone::remote_directory(Json command, runtime::Reply reply) {
    auto send = [this, command, reply](const std::string &zone) mutable {
        if (!remote_zones.contains(zone)) {
            try {
                routes.endpoint(zone);
                remote_zones[zone] = runtime::connect_service(io, data.config, zone);
            } catch (const std::exception &error) {
                reply({{"ok", false}, {"error", error.what()}});
                return;
            }
        }
        command["op"] = command["op"] == "reserve" ? "reserve-account" : "finish-account";
        command["session"] = "";
        remote_zones.at(zone)->request(std::move(command), [zone, reply](Json result) {
            result["zone"] = zone;
            reply(std::move(result));
        });
    };
    if (command.at("op") == "finish") {
        send(command.at("zone"));
        return;
    }
    social->request({{"op", "locate-account"}, {"session", ""}, {"account", command.at("account")}},
                    [send = std::move(send), reply](Json result) mutable {
                        if (!result.value("ok", false) || !result.value("found", false)) {
                            reply({{"ok", false}, {"error", "Recipient is not online"}});
                            return;
                        }
                        send(result.at("zone"));
                    });
}
} // namespace vco::services::detail
