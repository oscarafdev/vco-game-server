#include "vco/runtime/rpc.hpp"
#include "vco/protocol/codec.hpp"
#include "vco/runtime/write_batch.hpp"
namespace vco::runtime {
void Peer::start() {
    read_header();
}
void Peer::read_header() {
    auto self = shared_from_this();
    asio::async_read(socket_, asio::buffer(header_), [self](std::error_code error, std::size_t) {
        if (error) {
            self->close();
            return;
        }
        protocol::Reader reader(self->header_);
        auto length = reader.u32();
        if (length == 0 || length > 4 * 1024 * 1024) {
            self->close();
            return;
        }
        self->input_.resize(length);
        asio::async_read(self->socket_, asio::buffer(self->input_), [self](std::error_code e, std::size_t) {
            if (e) {
                self->close();
                return;
            }
            try {
                auto value = Json::from_cbor(self->input_);
                if (self->message)
                    self->message(std::move(value));
            } catch (const std::exception &exception) {
                log("rpc", exception.what());
                self->close();
                return;
            }
            self->read_header();
        });
    });
}
void Peer::send(Json value) {
    if (closed_)
        return;
    auto body = Json::to_cbor(value);
    protocol::Writer writer;
    writer.u32(body.size()).raw(body);
    queued_ += writer.data.size();
    if (queued_ > 16 * 1024 * 1024) {
        close();
        return;
    }
    output_.push_back(std::move(writer.data));
    if (output_.size() == 1)
        write();
}
void Peer::write() {
    auto self = shared_from_this();
    auto batch = std::make_shared<WriteBatch>(output_);
    asio::async_write(socket_, batch->buffers, [self, batch](std::error_code e, std::size_t) {
        if (e) {
            self->close();
            return;
        }
        batch->consume(self->output_, self->queued_);
        if (!self->output_.empty())
            self->write();
    });
}
void Peer::close() {
    if (closed_)
        return;
    closed_ = true;
    std::error_code ignored;
    socket_.close(ignored);
    if (disconnected)
        disconnected();
}
RpcClient::~RpcClient() {
    retry_.cancel();
    if (peer_)
        peer_->close();
}
void RpcClient::connect(const std::string &host, unsigned short port) {
    host_ = host;
    port_ = port;
    Tcp::resolver resolver(io_);
    std::error_code error;
    auto endpoints = resolver.resolve(host, std::to_string(port), error);
    if (error) {
        retry();
        return;
    }
    Tcp::socket socket(io_);
    asio::connect(socket, endpoints, error);
    if (error) {
        retry();
        return;
    }
    attach(std::move(socket));
}
void RpcClient::attach(Tcp::socket socket) {
    socket.set_option(Tcp::no_delay(true));
    peer_ = std::make_shared<Peer>(std::move(socket));
    connected_ = true;
    reconnect_delay_ = 100;
    auto weak = weak_from_this();
    peer_->message = [weak](Json message) {
        auto self = weak.lock();
        if (!self)
            return;
        auto id = message.value("reply", std::uint64_t{0});
        if (id) {
            auto it = self->pending_.find(id);
            if (it == self->pending_.end())
                return;
            auto callback = std::move(it->second);
            self->pending_.erase(it);
            callback(std::move(message));
        } else if (self->notification)
            self->notification(std::move(message));
    };
    peer_->disconnected = [weak] {
        auto self = weak.lock();
        if (!self)
            return;
        self->connected_ = false;
        if (self->availability)
            self->availability(false);
        auto callbacks = std::move(self->pending_);
        self->pending_.clear();
        for (auto &[id, callback] : callbacks) {
            (void)id;
            callback(Json{{"ok", false}, {"error", "service disconnected"}});
        }
        self->retry();
    };
    peer_->start();
    if (availability)
        availability(true);
}
void RpcClient::retry() {
    retry_.expires_after(std::chrono::milliseconds(reconnect_delay_));
    reconnect_delay_ = std::min(5000, reconnect_delay_ * 2);
    auto weak = weak_from_this();
    retry_.async_wait([weak](std::error_code error) {
        auto self = weak.lock();
        if (error || !self || self->connected_)
            return;
        auto resolver = std::make_shared<Tcp::resolver>(self->io_);
        auto socket = std::make_shared<Tcp::socket>(self->io_);
        resolver->async_resolve(
            self->host_, std::to_string(self->port_),
            [weak, resolver, socket](std::error_code resolved, Tcp::resolver::results_type endpoints) {
                auto client = weak.lock();
                if (!client)
                    return;
                if (resolved) {
                    client->retry();
                    return;
                }
                asio::async_connect(*socket, endpoints,
                                    [weak, socket](std::error_code connected, const Tcp::endpoint &) {
                                        auto target = weak.lock();
                                        if (!target)
                                            return;
                                        if (connected)
                                            target->retry();
                                        else
                                            target->attach(std::move(*socket));
                                    });
            });
    });
}
void RpcClient::request_once(Json value, Reply reply) {
    if (!connected_) {
        reply({{"ok", false}, {"error", "service disconnected"}});
        return;
    }
    auto id = ++next_;
    value["request"] = id;
    auto timer = std::make_shared<asio::steady_timer>(io_);
    timer->expires_after(std::chrono::seconds(10));
    auto weak = weak_from_this();
    pending_[id] = [timer, callback = std::move(reply)](Json response) {
        timer->cancel();
        callback(std::move(response));
    };
    timer->async_wait([weak, id](std::error_code error) {
        if (error)
            return;
        auto self = weak.lock();
        if (!self)
            return;
        auto found = self->pending_.find(id);
        if (found == self->pending_.end())
            return;
        auto callback = std::move(found->second);
        self->pending_.erase(found);
        callback({{"ok", false}, {"error", "service request timed out"}});
    });
    peer_->send(std::move(value));
}
RpcServer::RpcServer(asio::io_context &io, unsigned short port) : acceptor_(io) {
    acceptor_.open(Tcp::v4());
    acceptor_.set_option(Tcp::acceptor::reuse_address(true));
    acceptor_.bind(Tcp::endpoint(Tcp::v4(), port));
    acceptor_.listen();
    accept();
}
void RpcServer::close() {
    std::error_code ignored;
    acceptor_.close(ignored);
    for (auto &weak : peers_)
        if (auto peer = weak.lock())
            peer->close();
}
RpcServer::~RpcServer() {
    close();
    lifetime_.reset();
}
void RpcServer::accept() {
    acceptor_.async_accept([this, lifetime = std::weak_ptr<bool>(lifetime_)](std::error_code error,
                                                                             Tcp::socket socket) {
        if (lifetime.expired())
            return;
        if (!error) {
            socket.set_option(Tcp::no_delay(true));
            auto peer = std::make_shared<Peer>(std::move(socket));
            peers_.erase(std::remove_if(peers_.begin(), peers_.end(), [](auto &p) { return p.expired(); }),
                         peers_.end());
            peers_.push_back(peer);
            std::weak_ptr<Peer> weak = peer;
            peer->message = [this, weak, lifetime](Json message) {
                if (lifetime.expired())
                    return;
                auto target = weak.lock();
                if (!target)
                    return;
                auto id = message.value("request", std::uint64_t{0});
                Reply reply = [weak, id](Json result) {
                    if (auto p = weak.lock()) {
                        result["reply"] = id;
                        p->send(std::move(result));
                    }
                };
                try {
                    if (handler)
                        handler(std::move(message), reply, target);
                } catch (const std::exception &e) {
                    reply(Json{{"ok", false}, {"error", e.what()}});
                }
            };
            peer->start();
        }
        if (acceptor_.is_open())
            accept();
    });
}
std::shared_ptr<RpcClient> connect_service(asio::io_context &io, const Json &config,
                                           const std::string &role) {
    auto result = std::make_shared<RpcClient>(io);
    result->retry_storage_rejections(role == "storage");
    result->connect(config.at("Endpoints").at(role)[0], config.at("Endpoints").at(role)[1]);
    return result;
}
} // namespace vco::runtime
