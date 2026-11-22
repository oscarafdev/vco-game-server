#pragma once
#include "vco/common.hpp"
#include "vco/runtime/entity_ids.hpp"
#include <map>
namespace vco::runtime {
struct ZoneEndpoint {
    std::string id, host;
    unsigned short port;
};
// Static ownership by original scene ID. Missing entries belong to the default zone.
class ZoneRoutes {
    std::string default_, current_;
    std::map<int, std::string> scenes_;
    std::vector<ZoneEndpoint> nodes_;

  public:
    explicit ZoneRoutes(const Json &config);
    const std::string &owner(int scene) const;
    const ZoneEndpoint &endpoint(const std::string &id) const;
    EntityIdRange object_range(const std::string &id) const;
    const ZoneEndpoint &current() const {
        return endpoint(current_);
    }
    const std::vector<ZoneEndpoint> &nodes() const {
        return nodes_;
    }
};
} // namespace vco::runtime
