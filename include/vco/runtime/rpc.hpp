#pragma once
#include "vco/common.hpp"
#include <asio.hpp>
#include <deque>
#include <functional>
#include <memory>
#include <unordered_map>
namespace vco::runtime {
using Tcp = asio::ip::tcp;
using Reply = std::function<void(Json)>;
class Peer : public std::enable_shared_from_this<Peer> {
    Tcp::socket socket_;
    std::array<std::uint8_t, 4> header_{};
    Bytes input_;
    std::deque<Bytes> output_;
    std::size_t queued_ = 0;
    bool closed_ = false;
    void read_header();
    void write();

  public:
    std::function<void(Json)> message;
    std::function<void()> disconnected;
    explicit Peer(Tcp::socket socket) : socket_(std::move(socket)) {}
    void start();
    void send(Json value);
    void close();
    bool is_open() const {
        return !closed_;
    }
};
class RpcClient : public std::enable_shared_from_this<RpcClient> {
    asio::io_context &io_;
    std::shared_ptr<Peer> peer_;
    std::unordered_map<std::uint64_t, Reply> pending_;
    std::uint64_t next_ = 0;
    bool connected_ = false;
    bool retry_storage_rejections_ = false;
    std::string host_;
    unsigned short port_ = 0;
    int reconnect_delay_ = 100;
    asio::steady_timer retry_;
    void attach(Tcp::socket socket);
    void retry();
    void request_once(Json value, Reply reply);
    struct RejectedCall;

  public:
    std::function<void(Json)> notification;
    std::function<void(bool)> availability;
    explicit RpcClient(asio::io_context &io) : io_(io), retry_(io) {}
    ~RpcClient();
    void connect(const std::string &host, unsigned short port);
    void request(Json value, Reply reply);
    void retry_storage_rejections(bool enabled) {
        retry_storage_rejections_ = enabled;
    }
};
class RpcServer {
    Tcp::acceptor acceptor_;
    std::shared_ptr<bool> lifetime_ = std::make_shared<bool>(true);
    std::vector<std::weak_ptr<Peer>> peers_;
    void accept();

  public:
    using Handler = std::function<void(Json, Reply, std::shared_ptr<Peer>)>;
    Handler handler;
    RpcServer(asio::io_context &io, unsigned short port);
    ~RpcServer();
    unsigned short port() const {
        return acceptor_.local_endpoint().port();
    }
    void close();
};
std::shared_ptr<RpcClient> connect_service(asio::io_context &io, const Json &config, const std::string &role);
} // namespace vco::runtime
