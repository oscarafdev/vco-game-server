#include "zone/zone.hpp"
#include "vco/game/native_dialogue_resources.hpp"
namespace vco::services::detail {
namespace {
std::vector<std::uint32_t> reserved_objects(const game::Data &data) {
    std::vector<std::uint32_t> ids;
    for (const auto *rows : {&data.npcs, &data.monsters, &data.sea_data.at("Ships"), &data.links.at("Links")})
        for (auto &entry : *rows)
            ids.push_back(entry.at("Id").get<std::uint32_t>());
    for (auto &node : data.resources.at("Nodes"))
        ids.push_back(node.at("ObjectId").get<std::uint32_t>());
    return ids;
}
} // namespace
Zone::~Zone() {
    timer.cancel();
    server.handler = {};
    server.close();
}
Zone::Zone(asio::io_context &context, const Json &config)
    : io(context), routes(config), server(io, routes.current().port), timer(io),
      storage(runtime::connect_service(io, config, "storage")),
      social(runtime::connect_service(io, config, "social")), data(config),
      object_ids(routes.object_range(routes.current().id), reserved_objects(data)) {
    game::validate_dialogue_resources(data.npcs, data.config.at("ResourcePath").get<std::string>());
    directory = std::make_shared<game::AccountDirectory>(
        data,
        [storage = storage](Json command, auto complete) {
            storage->request(std::move(command), std::move(complete));
        },
        [this](Json command, auto complete) { remote_directory(std::move(command), std::move(complete)); });
    server.handler = [this](Json message, runtime::Reply reply, std::shared_ptr<runtime::Peer> peer) {
        handle(std::move(message), std::move(reply), std::move(peer));
    };
    social->notification = [this](Json event) {
        auto it = actors.find(event.value("session", std::string{}));
        if (it == actors.end())
            return;
        auto p = it->second.player;
        if (event.value("disconnect", false)) {
            retire(p, "Social session mailbox overflow");
            return;
        }
        if (!event.contains("social") || (p->leaving && !it->second.transfer) || !p->fault.empty())
            return;
        if (it->second.social_events.size() >= 256) {
            retire(p, "Social actor mailbox full");
            return;
        }
        it->second.social_events.push_back(std::move(event["social"]));
    };
    social->availability = [this](bool available) {
        if (!available)
            return;
        for (auto &[sid, actor] : actors) {
            auto p = actor.player;
            if (!p->leaving && p->fault.empty())
                refresh_social(p, true);
        }
    };
    tick();
}
} // namespace vco::services::detail
namespace vco::services {
ServiceLifetime zone(asio::io_context &io, const Json &config) {
    return std::make_shared<detail::Zone>(io, config);
}
} // namespace vco::services
