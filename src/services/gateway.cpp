#include "gateway/gateway.hpp"
#include <random>
namespace vco::services::detail {
namespace {
unsigned short listen_port(const Json &config, const std::string &name, int fallback) {
    auto port = config.value("GatewayListen", Json::object()).value(name, fallback);
    if (port < 1 || port > 65535)
        throw std::runtime_error("Invalid gateway listen port");
    return static_cast<unsigned short>(port);
}
} // namespace
Gateway::Gateway(asio::io_context &context, const Json &settings)
    : diagnostics(settings, "gateway"), io(context), config(settings), routes(settings),
      list(io, {runtime::Tcp::v4(), listen_port(config, "List", 7300)}),
      game(io, {runtime::Tcp::v4(), listen_port(config, "Game", 7301)}),
      auth(runtime::connect_service(io, config, "auth")),
      prefix(std::to_string(std::random_device{}()) + "-") {
    auth->availability = [this](bool available) {
        if (!available)
            unavailable({});
    };
    for (auto &node : routes.nodes()) {
        auto client = runtime::connect_service(io, config, node.id);
        client->availability = [this, id = node.id](bool available) {
            if (!available)
                unavailable(id);
        };
        client->notification = [this, id = node.id](Json event) { notify(id, std::move(event)); };
        zones.emplace(node.id, std::move(client));
    }
    accept(list, true);
    accept(game, false);
}
Gateway::~Gateway() {
    while (!connections.empty())
        connections.begin()->second->close();
    lifetime.reset();
    auth->availability = {};
    for (auto &[id, client] : zones) {
        (void)id;
        client->availability = {};
        client->notification = {};
    }
    std::error_code ignored;
    list.close(ignored);
    game.close(ignored);
}
void Gateway::unavailable(const std::string &zone) {
    std::vector<std::shared_ptr<Connection>> closing;
    for (auto &[sid, connection] : connections) {
        (void)sid;
        if (!connection->list &&
            (zone.empty() ? !connection->world
                          : connection->zone == zone || connection->pending_zone == zone))
            closing.push_back(connection);
    }
    for (auto &connection : closing)
        connection->close();
}
void Gateway::notify(const std::string &zone, Json event) {
    auto it = connections.find(event.value("session", std::string{}));
    if (it == connections.end())
        return;
    auto connection = it->second;
    if (!connection->world || connection->zone != zone)
        return;
    if (event.contains("migrate")) {
        connection->migrate(std::move(event["migrate"]));
        return;
    }
    if (!event.contains("packets") && !event.contains("disconnect"))
        diagnostics.record("event", "zone_notification", "unhandled", {{"Zone", zone}, {"Event", event}});
    for (auto &packet : event.value("packets", Json::array()))
        connection->send(bytes(packet));
    if (event.value("disconnect", false))
        connection->close();
}
void Gateway::shutdown(std::function<void()> complete) {
    list.close();
    game.close();
    while (!connections.empty())
        connections.begin()->second->close();
    complete();
}
void Gateway::accept(runtime::Tcp::acceptor &listener, bool listing) {
    listener.async_accept([this, &listener, listing, alive = std::weak_ptr<bool>(lifetime)](
                              std::error_code error, runtime::Tcp::socket socket) {
        if (alive.expired())
            return;
        if (!error) {
            socket.set_option(runtime::Tcp::no_delay(true));
            auto id = prefix + std::to_string(++next);
            auto connection = std::make_shared<Connection>(*this, std::move(socket), id, listing);
            connections[id] = connection;
            connection->start();
        }
        if (listener.is_open())
            accept(listener, listing);
    });
}
} // namespace vco::services::detail
namespace vco::services {
ServiceLifetime gateway(asio::io_context &io, const Json &config) {
    return std::make_shared<detail::Gateway>(io, config);
}
} // namespace vco::services
