#pragma once
#include "vco/runtime/rpc.hpp"
namespace vco::services {
class Service {
  public:
    virtual ~Service() = default;
    virtual void shutdown(std::function<void()> complete) {
        complete();
    }
};
using ServiceLifetime = std::shared_ptr<Service>;
ServiceLifetime gateway(asio::io_context &io, const Json &config);
ServiceLifetime auth(asio::io_context &io, const Json &config);
ServiceLifetime zone(asio::io_context &io, const Json &config);
ServiceLifetime social(asio::io_context &io, const Json &config);
ServiceLifetime storage(asio::io_context &io, const Json &config);
} // namespace vco::services
