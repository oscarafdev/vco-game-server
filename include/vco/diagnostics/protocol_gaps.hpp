#pragma once
#include "vco/common.hpp"
#include <memory>
#include <span>
namespace vco::diagnostics {
// One owner per service process. File I/O and aggregation run outside the simulation thread.
class ProtocolGaps {
    struct State;
    std::unique_ptr<State> state_;

  public:
    ProtocolGaps(const Json &config, std::string source);
    ~ProtocolGaps();
    ProtocolGaps(const ProtocolGaps &) = delete;
    ProtocolGaps &operator=(const ProtocolGaps &) = delete;
    void record(std::string kind, std::string code, std::string reason, Json context = Json::object(),
                std::span<const std::uint8_t> sample = {}) noexcept;
    void flush();
    Json snapshot() const;
};
} // namespace vco::diagnostics
