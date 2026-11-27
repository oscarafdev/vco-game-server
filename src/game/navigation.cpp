#include "vco/game/navigation.hpp"
#include "vco/game/native_ini.hpp"
#include "vco/game/search_areas.hpp"
#include <cmath>
#include <queue>
#include <sstream>
namespace vco::game {
std::shared_ptr<Navigation> Data::navigation(int id) {
    if (auto found = navigation_.find(id); found != navigation_.end())
        return found->second;
    try {
        const auto native = protocol::client_scene_id(protocol::client_variant(config), id);
        return navigation_[id] =
                   Navigation::load(config["ResourcePath"].get<std::string>(), native, scene(id).sea);
    } catch (const std::exception &exception) {
        log("navigation", std::to_string(id) + ": " + exception.what());
        return navigation_[id] = {};
    }
}
namespace {
float squared(Point a, Point b) {
    return (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z);
}
std::string lower(std::string text) {
    for (auto &c : text)
        c = std::tolower(static_cast<unsigned char>(c));
    return text;
}
} // namespace
bool Navigation::covers(Point from, Point to, float height) const {
    return (!grid_ || grid_->line(from, to)) &&
           surface_->covers(from, to, surface_->height(from).value_or(height));
}
std::optional<std::vector<Point>> Navigation::route(Point from, Point to, float height) const {
    if (!std::isfinite(from.x) || !std::isfinite(from.z) || !std::isfinite(to.x) || !std::isfinite(to.z) ||
        !std::isfinite(height))
        return {};
    if (!grid_)
        return surface_->route(from, to, height);
    auto start_cell = grid_->cell(from), end_cell = grid_->cell(to);
    if (!start_cell || !end_cell)
        return {};
    if (covers(from, to, height))
        return std::vector<Point>{to};
    for (auto &area : areas_)
        if (area.contains(from) && area.contains(to))
            return surface_->route(from, to, height);
    auto [sx, sz] = *start_cell;
    auto [tx, tz] = *end_cell;
    auto surface_covers = [&](Point a, Point b) {
        return surface_->covers(a, b, surface_->height(a).value_or(height));
    };
    if (sx == tx && sz == tz)
        return surface_covers(from, to) ? std::optional(std::vector<Point>{to}) : std::nullopt;
    if (!grid_->open(tx, tz))
        return {};
    int start = sz * grid_->columns + sx, end = tz * grid_->columns + tx;
    std::priority_queue<std::pair<int, int>, std::vector<std::pair<int, int>>, std::greater<>> pending;
    struct SearchNode {
        int cost = 0, parent = -1;
        bool closed = false;
    };
    std::unordered_map<int, SearchNode> nodes{{start, {}}};
    pending.push({0, start});
    while (!pending.empty()) {
        auto [priority, current] = pending.top();
        (void)priority;
        pending.pop();
        if (nodes.at(current).closed)
            continue;
        nodes.at(current).closed = true;
        if (current == end) {
            std::vector<Point> points{to};
            for (int node = nodes.at(end).parent; node != start; node = nodes.at(node).parent)
                points.push_back(grid_->center(node % grid_->columns, node / grid_->columns));
            std::reverse(points.begin(), points.end());
            std::vector<Point> result;
            auto at = from;
            for (std::size_t i = 0; i < points.size();) {
                auto last = i;
                for (std::size_t j = i + 1; j < points.size(); ++j)
                    if (covers(at, points[j], height))
                        last = j;
                result.push_back(points[last]);
                at = points[last];
                i = last + 1;
            }
            return result;
        }
        int cx = current % grid_->columns, cz = current / grid_->columns;
        auto at = current == start ? from : grid_->center(cx, cz);
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((dx == 0 && dz == 0) || !grid_->step(cx, cz, cx + dx, cz + dz))
                    continue;
                int next = (cz + dz) * grid_->columns + cx + dx;
                const auto found = nodes.find(next);
                if (found != nodes.end() && found->second.closed)
                    continue;
                int cost = nodes.at(current).cost + (dx != 0 && dz != 0 ? 14 : 10);
                if (found != nodes.end() && found->second.cost <= cost)
                    continue;
                auto destination = next == end ? to : grid_->center(cx + dx, cz + dz);
                bool covered;
                if (current == start || next == end)
                    covered = surface_covers(at, destination);
                else {
                    const auto edge = (std::uint64_t(current) << 32) | std::uint32_t(next);
                    if (const auto cached = edges_.find(edge); cached != edges_.end())
                        covered = cached->second;
                    else {
                        covered = surface_covers(at, destination);
                        if (edges_.size() < maximum_cached_edges)
                            edges_.emplace(edge, covered);
                    }
                }
                if (!covered)
                    continue;
                nodes.insert_or_assign(next, SearchNode{cost, current, false});
                int ax = std::abs(tx - cx - dx), az = std::abs(tz - cz - dz);
                pending.push({cost + 10 * std::max(ax, az) + 4 * std::min(ax, az), next});
            }
    }
    return {};
}
std::optional<std::vector<Point>> Navigation::to_range(Point from, Point target, float height,
                                                       float radius) const {
    if (!std::isfinite(radius) || radius <= 0)
        return {};
    float distance = std::sqrt(squared(from, target));
    if (distance <= radius)
        return std::vector<Point>{from};
    Point preferred{target.x + (from.x - target.x) / distance * radius,
                    target.z + (from.z - target.z) / distance * radius};
    while (squared(preferred, target) > radius * radius) {
        preferred.x = std::nextafter(preferred.x, target.x);
        preferred.z = std::nextafter(preferred.z, target.z);
    }
    if (auto direct = route(from, preferred, height))
        return direct;
    if (!grid_)
        return {};
    auto candidates = grid_->centers_in_radius(target, radius);
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](Point a, Point b) { return squared(a, from) < squared(b, from); });
    for (auto center : candidates)
        if (auto path = route(from, center, height))
            return path;
    return {};
}
std::shared_ptr<Navigation> Navigation::load(const std::filesystem::path &resource, int scene, bool sea) {
    auto scene_path = resolve_case(resource, "ini/scenes/" + std::to_string(scene) + ".ini");
    std::string model_path;
    std::map<std::string, std::string> models;
    for (const auto &section : read_native_ini(scene_path))
        for (const auto &[name, value] : section.entries) {
            const auto key = lower(name);
            if (key == "modelpath")
                model_path = value;
            else if (key == "filename" && !value.empty())
                models[lower(value)] = model_path + "/" + value + ".GM";
        }
    std::shared_ptr<Surface> surface;
    for (auto name : {"walk_patch", "walkpatch", "walk"})
        if (models.contains(name)) {
            surface = Surface::load(resolve_case(resource, "MODELS/" + models[name]));
            break;
        }
    if (!surface)
        return {};
    auto path = resolve_case(resource, "Path/" + std::to_string(scene) + ".path");
    std::optional<PathGrid> grid;
    std::vector<SearchArea> areas;
    if (!sea && std::filesystem::exists(path)) {
        auto bounds =
            ini_section(resolve_case(resource, "ini/window/map/" + std::to_string(scene) + ".ini"), "Path");
        if (bounds.contains("centerx") && bounds.contains("centerz") && bounds.contains("width") &&
            bounds.contains("height")) {
            MapFrame frame{std::stof(bounds["centerx"]), std::stof(bounds["centerz"]),
                           std::stof(bounds["width"]), std::stof(bounds["height"]), -1};
            grid = PathGrid::load(path, frame);
            areas = load_search_areas(resolve_case(resource, "Path/DisableArea.ini"), scene);
        }
    }
    return std::make_shared<Navigation>(std::move(surface), std::move(grid), std::move(areas));
}
} // namespace vco::game
