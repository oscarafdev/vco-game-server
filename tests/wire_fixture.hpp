#pragma once
#include "rpc_fixture.hpp"
#include "vco/protocol/codec.hpp"
// Actual framed client TCP, with shared receive state surviving cancellation callbacks.
struct WireFixture {
    struct State : std::enable_shared_from_this<State> {
        vco::runtime::Tcp::socket socket;
        vco::protocol::Deframer deframer;
        std::array<std::uint8_t, 65536> buffer{};
        std::vector<vco::Bytes> packets;
        bool closed = false;
        explicit State(asio::io_context &io) : socket(io) {}
        void read() {
            auto self = shared_from_this();
            socket.async_read_some(asio::buffer(buffer), [self](std::error_code error, std::size_t size) {
                if (error) {
                    self->closed = true;
                    return;
                }
                for (auto &packet : self->deframer.feed({self->buffer.data(), size}))
                    self->packets.push_back(std::move(packet));
                self->read();
            });
        }
        void close() {
            std::error_code ignored;
            socket.close(ignored);
            closed = true;
        }
    };
    std::shared_ptr<State> state;
    WireFixture(RpcFixture &fixture, unsigned short port) : state(std::make_shared<State>(fixture.io)) {
        state->socket.connect({asio::ip::make_address("127.0.0.1"), port});
        state->read();
        fixture.wait_until([&] { return !state->packets.empty(); });
    }
    ~WireFixture() {
        state->close();
    }
    void send(const vco::Bytes &packet) {
        auto framed = vco::protocol::frame(packet);
        asio::write(state->socket, asio::buffer(framed));
    }
    void send(const std::vector<vco::Bytes> &packets) {
        vco::Bytes joined;
        for (auto &packet : packets) {
            auto framed = vco::protocol::frame(packet);
            joined.insert(joined.end(), framed.begin(), framed.end());
        }
        asio::write(state->socket, asio::buffer(joined));
    }
    void close() {
        state->close();
    }
    bool entered(int scene, std::size_t since = 0) const {
        for (auto i = since; i < state->packets.size(); ++i) {
            auto &packet = state->packets[i];
            if (packet.size() >= 18 && vco::protocol::Reader(packet).u16() == 3 &&
                vco::protocol::Reader(packet).seek(14).u32() == static_cast<unsigned>(scene))
                return true;
        }
        return false;
    }
};
