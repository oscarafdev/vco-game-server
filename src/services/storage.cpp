#include "vco/services/services.hpp"
#include "vco/storage/repository.hpp"
#include <deque>
namespace vco::services {
namespace {
struct Storage : Service {
    asio::io_context &io;
    runtime::RpcServer server;
    asio::thread_pool worker{1};
    vco::storage::Repository repository;
    struct Request {
        Json command;
        runtime::Reply reply;
        std::size_t bytes;
    };
    std::deque<Request> pending;
    asio::steady_timer batch_timer;
    std::size_t queued_bytes = 0;
    std::uint64_t rejected = 0, batches = 0, completed = 0;
    std::size_t peak_requests = 0, peak_bytes = 0;
    bool working = false, timer_armed = false, closing = false;
    std::function<void()> drained;
    Storage(asio::io_context &io, const Json &config)
        : io(io), server(io, config["Endpoints"]["storage"][1]),
          repository(config["DatabasePath"].get<std::string>()), batch_timer(io) {
        server.handler = [this](Json request, runtime::Reply reply, std::shared_ptr<runtime::Peer>) {
            if (request.at("op") == "metrics") {
                reply({{"ok", true},
                       {"WaitingRequests", pending.size()},
                       {"QueuedBytes", queued_bytes},
                       {"PeakWaitingRequests", peak_requests},
                       {"PeakQueuedBytes", peak_bytes},
                       {"RejectedRequests", rejected},
                       {"CompletedRequests", completed},
                       {"Batches", batches},
                       {"Draining", closing}});
                return;
            }
            auto bytes = request.dump().size();
            if (closing || pending.size() >= 1024 || bytes > 32 * 1024 * 1024 - queued_bytes) {
                ++rejected;
                reply({{"ok", false},
                       {"error", "Storage queue unavailable"},
                       {"retryable", !closing},
                       {"applied", false}});
                return;
            }
            queued_bytes += bytes;
            pending.push_back({std::move(request), std::move(reply), bytes});
            peak_requests = std::max(peak_requests, pending.size());
            peak_bytes = std::max(peak_bytes, queued_bytes);
            if (working)
                return;
            if (pending.size() >= 64) {
                flush();
                return;
            }
            if (timer_armed)
                return;
            timer_armed = true;
            batch_timer.expires_after(std::chrono::milliseconds(2));
            batch_timer.async_wait([this](std::error_code error) {
                if (error)
                    return;
                timer_armed = false;
                flush();
            });
        };
    }
    void flush() {
        if (working)
            return;
        if (pending.empty()) {
            finish_shutdown();
            return;
        }
        batch_timer.cancel();
        timer_armed = false;
        working = true;
        ++batches;
        std::vector<Request> batch;
        while (!pending.empty() && batch.size() < 64) {
            batch.push_back(std::move(pending.front()));
            pending.pop_front();
        }
        asio::post(worker, [this, batch = std::move(batch)]() mutable {
            std::vector<Json> commands;
            commands.reserve(batch.size());
            for (auto &request : batch)
                commands.push_back(std::move(request.command));
            std::vector<Json> results;
            try {
                results = repository.apply_batch(commands);
            } catch (const std::exception &error) {
                results.assign(batch.size(), Json{{"ok", false}, {"error", error.what()}});
            }
            // No response leaves the worker before the shared durable COMMIT succeeds.
            asio::post(io, [this, batch = std::move(batch), results = std::move(results)]() mutable {
                for (std::size_t i = 0; i < batch.size(); ++i) {
                    ++completed;
                    queued_bytes -= batch[i].bytes;
                    batch[i].reply(std::move(results[i]));
                }
                working = false;
                if (!pending.empty())
                    flush();
                else
                    finish_shutdown();
            });
        });
    }
    void finish_shutdown() {
        if (closing && !working && pending.empty() && drained) {
            auto complete = std::move(drained);
            asio::post(io, std::move(complete));
        }
    }
    ~Storage() {
        worker.join();
    }
    void shutdown(std::function<void()> complete) override {
        closing = true;
        drained = std::move(complete);
        batch_timer.cancel();
        timer_armed = false;
        flush();
    }
};
} // namespace
ServiceLifetime storage(asio::io_context &io, const Json &config) {
    return std::make_shared<Storage>(io, config);
}
} // namespace vco::services
