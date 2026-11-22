#pragma once
#include "vco/runtime/rpc.hpp"
#include <optional>
#include <set>
struct RpcFixture {
    asio::io_context io;
    std::set<unsigned short> allocated_ports;
    unsigned short port() {
        for (int i = 0; i < 256; ++i) {
            vco::runtime::Tcp::acceptor reservation(io, {vco::runtime::Tcp::v4(), 0});
            auto candidate = reservation.local_endpoint().port();
            if (allocated_ports.insert(candidate).second)
                return candidate;
        }
        throw std::runtime_error("Could not reserve a distinct fixture TCP port");
    }
    std::shared_ptr<vco::runtime::RpcClient> connect(unsigned short port) {
        auto client = std::make_shared<vco::runtime::RpcClient>(io);
        client->connect("127.0.0.1", port);
        return client;
    }
    void settle(std::chrono::milliseconds duration) {
        io.restart();
        io.run_for(duration);
    }
    template <class Predicate> void wait_until(Predicate complete) {
        auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!complete() && std::chrono::steady_clock::now() < deadline)
            settle(std::chrono::milliseconds(5));
        if (!complete())
            throw std::runtime_error("Timed out waiting for fixture I/O");
    }
    vco::Json request(const std::shared_ptr<vco::runtime::RpcClient> &client, vco::Json command) {
        auto result = std::make_shared<std::optional<vco::Json>>();
        client->request(std::move(command), [result](vco::Json value) { *result = std::move(value); });
        wait_until([&] { return result->has_value(); });
        return std::move(**result);
    }
};
