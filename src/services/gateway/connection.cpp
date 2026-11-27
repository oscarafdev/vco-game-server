#include "gateway.hpp"
#include "vco/runtime/write_batch.hpp"
namespace vco::services::detail {
Connection::Connection(Gateway &gateway, runtime::Tcp::socket stream, std::string session, bool listing)
    : owner(gateway), owner_lifetime(gateway.lifetime), socket(std::move(stream)), id(std::move(session)),
      zone(gateway.routes.current().id), list(listing) {}
void Connection::start() {
    send(protocol::handshake());
    read();
}
void Connection::read() {
    auto self = shared_from_this();
    socket.async_read_some(asio::buffer(input), [self](std::error_code error, std::size_t size) {
        if (error) {
            self->close();
            return;
        }
        try {
            for (auto &packet : self->deframer.feed({self->input.data(), size})) {
                if (self->commands.size() >= 256)
                    throw std::length_error("Input queue full");
                self->commands.push_back(std::move(packet));
            }
            self->pump();
        } catch (const std::exception &error) {
            self->owner.diagnostics.record("packet", "framing", "processing_error",
                                            {{"Session", self->id}, {"Bytes", size}});
            log("gateway", error.what());
            self->close();
            return;
        }
        self->read();
    });
}
void Connection::send(Bytes packet) {
    if (closed)
        return;
    auto framed = protocol::frame(packet);
    queued += framed.size();
    if (queued > 4 * 1024 * 1024) {
        close();
        return;
    }
    output.push_back(std::move(framed));
    if (output.size() == 1)
        write();
}
void Connection::write() {
    auto self = shared_from_this();
    auto batch = std::make_shared<runtime::WriteBatch>(output);
    asio::async_write(socket, batch->buffers, [self, batch](std::error_code error, std::size_t) {
        if (error) {
            self->close();
            return;
        }
        batch->consume(self->output, self->queued);
        if (!self->output.empty())
            self->write();
    });
}
void Connection::fail() {
    send(protocol::Writer(0).u8(18).data);
    close();
}
void Connection::pump() {
    if (closed || busy || migrating || commands.empty())
        return;
    auto packet = std::move(commands.front());
    commands.pop_front();
    if (list) {
        const auto opcode = packet.size() >= 2 ? protocol::Reader(packet).u16() : -1;
        if (opcode == 7)
            send(protocol::server_list(owner.config));
        else if (opcode != 6 && !(opcode == 0x17 &&
                                  protocol::client_variant(owner.config) == protocol::ClientVariant::BountyBay))
            owner.diagnostics.record("packet", std::to_string(opcode), "unhandled",
                                     {{"Session", id}, {"Phase", "server_list"}}, packet);
        pump();
        return;
    }
    busy = true;
    auto self = shared_from_this();
    auto service = world ? owner.zones.at(zone) : owner.auth;
    auto command = Json{{"op", "packet"}, {"session", id}, {"body", Json::binary(packet)}};
    service->request(std::move(command), [self, packet = std::move(packet)](Json result) {
        if (self->closed)
            return;
        if (!result.value("ok", true)) {
            const auto error = result.value("error", std::string("request rejected"));
            const auto reason = error.find("timed out") != std::string::npos ? "timeout"
                                : error.find("disconnected") != std::string::npos ? "transport_error" : "rejected";
            self->owner.diagnostics.record("rpc", self->world ? self->zone : "auth", reason,
                {{"Session", self->id}, {"Operation", "packet"},
                 {"Error", error},
                 {"PacketBytes", packet.size()}});
            self->fail();
            return;
        }
        for (auto &body : result.value("packets", Json::array()))
            self->send(bytes(body));
        if (result.value("resubmit", false))
            self->commands.push_front(packet);
        if (result.contains("enter")) {
            auto entry = result["enter"];
            auto target = self->owner.routes.owner(entry.value("scene", 0));
            self->enter_zone(target, std::move(entry), [self](Json joined) {
                if (self->closed)
                    return;
                if (!joined.value("ok", false)) {
                    self->fail();
                    return;
                }
                self->world = true;
                for (auto &packet : joined.value("packets", Json::array()))
                    self->send(bytes(packet));
                self->busy = false;
                self->pump();
            });
        } else {
            self->busy = false;
            self->pump();
        }
    });
}
void Connection::close() {
    if (closed)
        return;
    closed = true;
    std::error_code ignored;
    socket.close(ignored);
    if (!list) {
        owner.auth->request({{"op", "close"}, {"session", id}}, [](Json) {});
        owner.zones.at(zone)->request({{"op", "leave"}, {"session", id}}, [](Json) {});
        if (!pending_zone.empty() && pending_zone != zone)
            owner.zones.at(pending_zone)->request({{"op", "leave"}, {"session", id}}, [](Json) {});
    }
    owner.connections.erase(id);
}
} // namespace vco::services::detail
