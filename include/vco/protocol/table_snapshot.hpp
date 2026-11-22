#pragma once
#include "vco/protocol/packets.hpp"
namespace vco::protocol {
class TableSnapshot {
    std::string name_;
    Json rows_ = Json::array();

  public:
    explicit TableSnapshot(std::string name) : name_(std::move(name)) {}
    void reset() {
        rows_ = Json::array();
    }
    std::vector<Bytes> replace(const Packets &packets, const Json &rows);
};
} // namespace vco::protocol
