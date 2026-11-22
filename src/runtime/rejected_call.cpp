#include "vco/runtime/rpc.hpp"
namespace vco::runtime {
// Retry only an explicit rejection before application. A lost or ambiguous reply is never replayed.
struct RpcClient::RejectedCall : std::enable_shared_from_this<RejectedCall> {
    std::weak_ptr<RpcClient> client;
    Json command;
    Reply complete;
    asio::steady_timer timer;
    std::chrono::steady_clock::time_point deadline =
        std::chrono::steady_clock::now() + std::chrono::seconds(10);
    int delay_ms = 25;
    RejectedCall(std::weak_ptr<RpcClient> owner, asio::io_context &io, Json value, Reply reply)
        : client(std::move(owner)), command(std::move(value)), complete(std::move(reply)), timer(io) {}
    void attempt() {
        auto target = client.lock();
        if (!target)
            return;
        auto self = shared_from_this();
        target->request_once(command, [self](Json result) {
            if (!result.value("ok", false) && result.value("retryable", false) &&
                !result.value("applied", true) && std::chrono::steady_clock::now() < self->deadline) {
                self->timer.expires_after(std::chrono::milliseconds(self->delay_ms));
                self->delay_ms = std::min(250, self->delay_ms * 2);
                self->timer.async_wait([self](std::error_code error) {
                    if (!error)
                        self->attempt();
                });
                return;
            }
            auto done = std::move(self->complete);
            done(std::move(result));
        });
    }
};
void RpcClient::request(Json value, Reply reply) {
    if (!retry_storage_rejections_) {
        request_once(std::move(value), std::move(reply));
        return;
    }
    std::make_shared<RejectedCall>(weak_from_this(), io_, std::move(value), std::move(reply))->attempt();
}
} // namespace vco::runtime
