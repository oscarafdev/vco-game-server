#include "gateway.hpp"
namespace vco::services::detail {
void Connection::enter_zone(std::string target, Json entry, std::function<void(Json)> complete,
                            std::size_t hops) {
    if (hops >= owner.zones.size() || !owner.zones.contains(target)) {
        owner.zones.at(zone)->request({{"op", "release-entry"},
                                       {"session", id},
                                       {"account", entry.at("account")},
                                       {"owner", entry.value("previousOwner", id)}},
                                      [](Json) {});
        complete({{"ok", false}, {"error", "Invalid world-zone redirect"}});
        return;
    }
    pending_zone = target;
    auto self = shared_from_this();
    owner.zones.at(target)->request(
        {{"op", "join"}, {"session", id}, {"enter", entry}},
        [self, target, entry, complete = std::move(complete), hops](Json joined) mutable {
            if (self->closed) {
                if (self->owner_lifetime.expired())
                    return;
                self->owner.zones.at(target)->request({{"op", "leave"}, {"session", self->id}}, [](Json) {});
                if (joined.contains("redirect"))
                    self->owner.zones.at(target)->request({{"op", "release-entry"},
                                                           {"session", self->id},
                                                           {"account", joined["enter"]["account"]},
                                                           {"owner", joined["enter"]["previousOwner"]}},
                                                          [](Json) {});
                else
                    self->owner.zones.at(target)->request({{"op", "release-entry"},
                                                           {"session", self->id},
                                                           {"account", entry["account"]},
                                                           {"owner", entry.value("previousOwner", self->id)}},
                                                          [](Json) {});
                return;
            }
            if (joined.contains("redirect") && joined.value("ok", false)) {
                self->enter_zone(joined.at("redirect"), joined.at("enter"), std::move(complete), hops + 1);
                return;
            }
            self->pending_zone.clear();
            if (joined.value("ok", false))
                self->zone = target;
            else {
                self->owner.zones.at(target)->request({{"op", "leave"}, {"session", self->id}}, [](Json) {});
                self->owner.zones.at(target)->request({{"op", "release-entry"},
                                                       {"session", self->id},
                                                       {"account", entry["account"]},
                                                       {"owner", entry.value("previousOwner", self->id)}},
                                                      [](Json) {});
            }
            complete(std::move(joined));
        });
}
void Connection::migrate(Json transfer) {
    auto next_id = transfer.at("id").get<std::string>();
    if (migrating) {
        if (transfer_id != next_id)
            fail();
        return;
    }
    auto target = transfer.at("zone").get<std::string>();
    if (target == zone || !owner.zones.contains(target)) {
        fail();
        return;
    }
    migrating = true;
    transfer_id = next_id;
    auto source = zone;
    auto self = shared_from_this();
    // Same RPC stream: detach is a barrier after every input already sent to the source actor.
    owner.zones.at(source)->request(
        {{"op", "detach-transfer"}, {"session", id}, {"id", next_id}},
        [self, source, target, transfer = std::move(transfer)](Json detached) mutable {
            if (self->closed)
                return;
            if (!detached.value("ok", false)) {
                self->fail();
                return;
            }
            auto pending = detached.value("commands", Json::array());
            if (pending.size() + self->commands.size() > 512) {
                self->fail();
                return;
            }
            for (auto it = pending.rbegin(); it != pending.rend(); ++it)
                self->commands.push_front(bytes(*it));
            for (auto &packet : detached.value("packets", Json::array()))
                self->send(bytes(packet));
            self->enter_zone(target, std::move(transfer["enter"]), [self, source](Json joined) {
                if (self->closed)
                    return;
                if (!joined.value("ok", false)) {
                    self->fail();
                    return;
                }
                for (auto &packet : joined.value("packets", Json::array()))
                    self->send(bytes(packet));
                self->owner.zones.at(source)->request(
                    {{"op", "complete-transfer"}, {"session", self->id}, {"id", self->transfer_id}},
                    [](Json) {});
                self->migrating = false;
                self->transfer_id.clear();
                self->pump();
            });
        });
}
} // namespace vco::services::detail
