#include "vco/runtime/zone_routes.hpp"
#include <limits>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void zone_routes_tests() {
    using namespace vco;
    using namespace vco::runtime;
    Json config = {
        {"Endpoints", {{"zone", Json::array({"west", 7402})}, {"zone-east", Json::array({"east", 7502})}}}};
    ZoneRoutes original(config);
    check(original.nodes().size() == 1 && original.owner(1032002) == "zone" &&
              original.current().host == "west" && original.current().port == 7402,
          "Unconfigured routing retains one world process and its original endpoint");
    config["ZoneRouting"] = {
        {"Default", "zone"},
        {"Scenes", {{"1032001", "zone-east"}, {"1032002", "zone-east"}, {"1032003", "zone-east"}}}};
    config["ZoneId"] = "zone-east";
    ZoneRoutes routes(config);
    auto west = routes.object_range("zone"), east = routes.object_range("zone-east");
    check(west.first >= 1u << 22 && west.end <= east.first && east.end <= 1u << 24,
          "World-zone public IDs are disjoint and exactly representable by beta float paths");
    check(routes.owner(1024002) == "zone" && routes.owner(1000001) == "zone" &&
              routes.owner(1900002) == "zone" && routes.owner(1032002) == "zone-east" &&
              routes.current().port == 7502 && routes.nodes().size() == 2,
          "Static partition retains scene IDs and assigns only configured Alexander maps to the second world "
          "process");
    check(routes.owner(0) == "zone" && routes.owner(std::numeric_limits<int>::max()) == "zone",
          "Legacy or unknown scene IDs use default ownership until native scene validation resolves their "
          "destination");
    auto reject = [](Json invalid) {
        bool failed = false;
        try {
            ZoneRoutes check(invalid);
        } catch (const std::exception &) {
            failed = true;
        }
        if (!failed)
            throw std::runtime_error("Malformed zone ownership configuration accepted");
    };
    for (auto key : {"0", "01032002", "+1032002", "1032002junk", "-1", "2147483648"}) {
        auto bad = config;
        bad["ZoneRouting"]["Scenes"][key] = "zone-east";
        reject(bad);
    }
    for (auto port : std::vector<Json>{0, -1, 65536, 7402.5, "7402", true}) {
        auto bad = config;
        bad["Endpoints"]["zone-east"][1] = port;
        reject(bad);
    }
    for (auto host : {"", "bad host", "bad\nhost"}) {
        auto bad = config;
        bad["Endpoints"]["zone-east"][0] = host;
        reject(bad);
    }
    auto bad = config;
    bad["ZoneRouting"]["Scenes"]["1032002"] = "unconfigured";
    reject(bad);
    bad = config;
    bad["ZoneId"] = "unconfigured";
    reject(bad);
    bad = config;
    bad["ZoneRouting"]["Default"] = "social";
    reject(bad);
    bad = config;
    bad["ZoneRouting"]["Scenes"] = Json::array();
    reject(bad);
    std::cout << "PASS static world-zone ownership: legacy default, exact original scene IDs, explicit "
                 "endpoints and invalid configuration refusal\n";
}
