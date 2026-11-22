#include "vco/game/world.hpp"
#include "zone.hpp"
namespace vco::services::detail {
void Zone::join(const std::string &sid, Json entry, const std::shared_ptr<runtime::Peer> &peer,
                runtime::Reply reply) {
    if (draining || actors.contains(sid) || pending_entries.contains(sid)) {
        reply({{"ok", false}, {"error", "Zone unavailable for entry"}});
        return;
    }
    std::string account = entry.at("account");
    auto lease_owner = "zone/" + game::uuid();
    auto pending = std::make_shared<PendingEntry>();
    pending->gateway = peer;
    pending_entries.emplace(sid, pending);
    ++joining;
    storage->request(
        {{"op", "handoff"},
         {"account", account},
         {"previousOwner", entry.value("previousOwner", sid)},
         {"owner", lease_owner}},
        [this, sid, entry, account, peer, reply, lease_owner, pending](Json loaded) {
            --joining;
            pending_entries.erase(sid);
            if (draining || pending->cancelled || !peer->is_open() || !loaded.value("ok", false)) {
                storage->request({{"op", "release"}, {"account", account}, {"owner", lease_owner}},
                                 [](Json) {});
                reply({{"ok", false}, {"error", "World entry interrupted"}});
                return;
            }
            auto p = std::make_shared<game::Player>(data, sid);
            p->lease_token = lease_owner;
            p->account = account;
            p->slot = entry.at("slot");
            p->document = loaded.at("document");
            p->revision = loaded.at("revision");
            runtime::EntityIds::Lease object_id;
            try {
                object_id = object_ids.acquire();
                p->object = object_id.get();
                p->begin(entry.value("transfer", Json::object()));
                for (auto &event : entry.value("socialEvents", Json::array()))
                    p->apply_social(event);
            } catch (const std::exception &e) {
                storage->request({{"op", "release"}, {"account", account}, {"owner", lease_owner}},
                                 [](Json) {});
                reply({{"ok", false}, {"error", e.what()}});
                return;
            }
            if (routes.owner(p->scene) != routes.current().id) {
                auto redirected = entry;
                redirected["previousOwner"] = lease_owner;
                reply({{"ok", true}, {"redirect", routes.owner(p->scene)}, {"enter", std::move(redirected)}});
                return;
            }
            actors[sid] = {p, peer, false, Json::object(), {}, std::move(object_id), {}, {}, {}};
            bind_player(p);
            auto enter_world = [this, p, peer, reply] {
                p->checkpoint();
                persist(p, [this, p, peer, reply](Json result) {
                    if (!result.value("ok", false)) {
                        reply(result);
                        retire(p, result.dump());
                        return;
                    }
                    if (!peer->is_open()) {
                        p->leaving = true;
                        reply({{"ok", false}, {"error", "Gateway disconnected during world entry"}});
                        return;
                    }
                    data.world->join(p);
                    Json joined = {{"ok", true}, {"packets", Json::array()}};
                    for (auto &packet : p->output)
                        joined["packets"].push_back(Json::binary(packet));
                    p->output.clear();
                    reply(std::move(joined));
                });
            };
            if (entry.contains("transfer")) {
                p->busy = true;
                social->request({{"op", "accept-handoff"},
                                 {"session", sid},
                                 {"ticket", entry.value("socialTicket", std::string{})}},
                                [this, p, enter_world, reply](Json result) {
                                    p->busy = false;
                                    if (!result.value("ok", false) || p->leaving) {
                                        reply({{"ok", false}, {"error", "Social session handoff failed"}});
                                        retire(p);
                                        return;
                                    }
                                    enter_world();
                                });
            } else
                enter_world();
        });
}
} // namespace vco::services::detail
