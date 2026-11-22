#include "vco/runtime/rpc.hpp"
void rpc_tests() {
    using namespace vco;
    using namespace vco::runtime;
    asio::io_context io;
    auto server = std::make_unique<RpcServer>(io, 0);
    auto port = server->port();
    auto client = std::make_shared<RpcClient>(io);
    client->retry_storage_rejections(true);
    client->connect("127.0.0.1", port);
    int applied = 0, failed = 0, reconnected = 0;
    bool passed = false;
    std::unique_ptr<RpcServer> replacement;
    asio::steady_timer deadline(io);
    deadline.expires_after(std::chrono::seconds(3));
    deadline.async_wait([&](std::error_code error) {
        if (!error)
            io.stop();
    });
    server->handler = [&](Json command, Reply, std::shared_ptr<Peer>) {
        if (command["op"] != "mutate")
            throw std::runtime_error("Unexpected RPC fixture command");
        ++applied;
        // Simulate a committed request whose response is lost during service restart.
        server->close();
        replacement = std::make_unique<RpcServer>(io, port);
        replacement->handler = [&](Json request, Reply reply, std::shared_ptr<Peer>) {
            if (request["op"] == "mutate")
                ++applied;
            reply({{"ok", true}, {"applied", applied}});
        };
    };
    client->availability = [&](bool connected) {
        if (!connected)
            return;
        ++reconnected;
        client->request({{"op", "inspect"}}, [&](Json result) {
            passed = result.value("ok", false) && result["applied"] == 1;
            io.stop();
        });
    };
    client->request({{"op", "mutate"}}, [&](Json result) {
        if (!result.value("ok", true))
            ++failed;
    });
    io.run();
    if (!passed || applied != 1 || failed != 1 || reconnected != 1)
        throw std::runtime_error(
            "Internal RPC must reconnect after service restart without replaying ambiguous mutations");
    client->availability = {};
    client.reset();
    replacement.reset();
    server.reset();
    deadline.cancel();
    io.restart();
    io.run_for(std::chrono::milliseconds(20));
    for (int i = 0; i < 20; ++i) {
        auto transient = std::make_unique<RpcServer>(io, 0);
        transient.reset();
        io.restart();
        io.run_for(std::chrono::milliseconds(1));
    }
    Tcp::acceptor unused(io, {Tcp::v4(), 0});
    auto unavailable_port = unused.local_endpoint().port();
    unused.close();
    auto delayed = std::make_shared<RpcClient>(io);
    int initial_failures = 0, connected_later = 0, requests = 0;
    delayed->availability = [&](bool up) {
        if (up) {
            ++connected_later;
            delayed->request({{"op", "inspect"}}, [](Json) {});
        }
    };
    delayed->connect("127.0.0.1", unavailable_port);
    delayed->request({{"op", "mutate"}}, [&](Json result) { initial_failures += !result.value("ok", true); });
    auto late_server = std::make_unique<RpcServer>(io, unavailable_port);
    late_server->handler = [&](Json request, Reply reply, std::shared_ptr<Peer>) {
        if (request["op"] != "inspect")
            throw std::runtime_error("Initial failed mutations must not be replayed");
        ++requests;
        reply({{"ok", true}});
    };
    io.restart();
    io.run_for(std::chrono::milliseconds(300));
    if (initial_failures != 1 || connected_later != 1 || requests != 1)
        throw std::runtime_error("Initial zone unavailability must retry connection without bringing down "
                                 "healthy gateway routes or replaying commands");
    delayed->availability = {};
    delayed.reset();
    late_server.reset();
    io.restart();
    io.run_for(std::chrono::milliseconds(5));
    std::cout
        << "PASS internal service restart, pending-request failure and reconnect without mutation replay\n";
}
