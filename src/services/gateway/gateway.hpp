#pragma once
#include "vco/diagnostics/protocol_gaps.hpp"
#include "vco/protocol/packets.hpp"
#include "vco/runtime/zone_routes.hpp"
#include "vco/services/services.hpp"
namespace vco::services::detail {
struct Gateway;
struct Connection : std::enable_shared_from_this<Connection> {
    Gateway &owner;
    std::weak_ptr<bool> owner_lifetime;
    runtime::Tcp::socket socket;
    std::string id, zone, pending_zone, transfer_id;
    bool list = false, world = false, busy = false, closed = false, migrating = false;
    protocol::Deframer deframer;
    std::array<std::uint8_t, 65536> input{};
    std::deque<Bytes> output, commands;
    std::size_t queued = 0;
    Connection(Gateway &gateway, runtime::Tcp::socket stream, std::string session, bool listing);
    void start();
    void read();
    void send(Bytes packet);
    void write();
    void pump();
    void close();
    void fail();
    void enter_zone(std::string target, Json entry, std::function<void(Json)> complete, std::size_t hops = 0);
    void migrate(Json transfer);
};
struct Gateway : Service {
    diagnostics::ProtocolGaps diagnostics;
    std::shared_ptr<bool> lifetime = std::make_shared<bool>(true);
    asio::io_context &io;
    Json config;
    runtime::ZoneRoutes routes;
    runtime::Tcp::acceptor list, game;
    std::shared_ptr<runtime::RpcClient> auth;
    std::map<std::string, std::shared_ptr<runtime::RpcClient>> zones;
    std::unordered_map<std::string, std::shared_ptr<Connection>> connections;
    std::string prefix;
    std::uint64_t next = 0;
    Gateway(asio::io_context &context, const Json &config);
    ~Gateway() override;
    void shutdown(std::function<void()> complete) override;
    void accept(runtime::Tcp::acceptor &listener, bool listing);
    void unavailable(const std::string &zone);
    void notify(const std::string &zone, Json event);
};
} // namespace vco::services::detail
