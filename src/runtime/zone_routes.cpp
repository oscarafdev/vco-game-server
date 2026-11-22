#include "vco/runtime/zone_routes.hpp"
#include <algorithm>
#include <charconv>
#include <set>
namespace vco::runtime {
namespace {
void validate_id(const std::string &id) {
    if (id.empty() || id.size() > 64 || id == "auth" || id == "social" || id == "storage" ||
        id == "gateway" || !std::all_of(id.begin(), id.end(), [](unsigned char c) {
            return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '-' ||
                   c == '_' || c == '.';
        }))
        throw std::runtime_error("Invalid world-zone identifier");
}
int scene_id(const std::string &text) {
    int scene = 0;
    auto result = std::from_chars(text.data(), text.data() + text.size(), scene);
    if (text.empty() || text[0] == '0' || result.ec != std::errc{} ||
        result.ptr != text.data() + text.size() || scene <= 0 || std::to_string(scene) != text)
        throw std::runtime_error("Zone routing requires canonical positive original scene IDs");
    return scene;
}
} // namespace
ZoneRoutes::ZoneRoutes(const Json &config) {
    auto routes = config.value("ZoneRouting", Json::object());
    if (!routes.is_object())
        throw std::runtime_error("ZoneRouting must be an object");
    default_ = routes.value("Default", std::string("zone"));
    validate_id(default_);
    auto mappings = routes.value("Scenes", Json::object());
    if (!mappings.is_object())
        throw std::runtime_error("Zone scene ownership must be an object");
    std::set<std::string> ids{default_};
    for (auto it = mappings.begin(); it != mappings.end(); ++it) {
        auto id = it.value().get<std::string>();
        validate_id(id);
        ids.insert(id);
        scenes_.emplace(scene_id(it.key()), std::move(id));
    }
    const auto &endpoints = config.at("Endpoints");
    auto add = [&](const std::string &id) {
        const auto &entry = endpoints.at(id);
        if (!entry.is_array() || entry.size() != 2 || !entry[0].is_string() || !entry[1].is_number_integer())
            throw std::runtime_error("World-zone endpoint requires host and integer TCP port");
        auto host = entry[0].get<std::string>();
        auto port = entry[1].get<std::int64_t>();
        if (host.empty() || host.size() > 255 || host.find('\0') != std::string::npos ||
            host.find_first_of(" \r\n\t") != std::string::npos || port < 1 || port > 65535)
            throw std::runtime_error("Invalid world-zone host or TCP port");
        nodes_.push_back({id, std::move(host), static_cast<unsigned short>(port)});
    };
    add(default_);
    ids.erase(default_);
    for (auto &id : ids)
        add(id);
    current_ = config.value("ZoneId", default_);
    endpoint(current_);
}
const std::string &ZoneRoutes::owner(int scene) const {
    auto it = scenes_.find(scene);
    return it == scenes_.end() ? default_ : it->second;
}
const ZoneEndpoint &ZoneRoutes::endpoint(const std::string &id) const {
    for (auto &node : nodes_)
        if (node.id == id)
            return node;
    throw std::runtime_error("World-zone identifier has no configured scene ownership");
}
EntityIdRange ZoneRoutes::object_range(const std::string &id) const {
    constexpr std::uint32_t first = 1u << 22, end = 1u << 24;
    // These IDs remain exact even on beta interface paths which represent an ID as a float.
    auto capacity = (end - first) / nodes_.size();
    if (!capacity)
        throw std::runtime_error("Too many world zones for beta public object identifiers");
    for (std::size_t i = 0; i < nodes_.size(); ++i)
        if (nodes_[i].id == id)
            return {first + static_cast<std::uint32_t>(i * capacity),
                    first + static_cast<std::uint32_t>((i + 1) * capacity)};
    throw std::runtime_error("Cannot allocate public objects for an unconfigured zone");
}
} // namespace vco::runtime
