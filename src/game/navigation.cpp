#include "vco/game/navigation.hpp"
#include "vco/game/search_areas.hpp"
#include <cmath>
#include <queue>
#include <set>
#include <sstream>
namespace vco::game {
std::shared_ptr<Navigation> Data::navigation(int id) {
    if (auto found = navigation_.find(id); found != navigation_.end())
        return found->second;
    try {
        return navigation_[id] =
                   Navigation::load(config["ResourcePath"].get<std::string>(), id, scene(id).sea);
    } catch (const std::exception &exception) {
        log("navigation", std::to_string(id) + ": " + exception.what());
        return navigation_[id] = {};
    }
}
namespace {
float squared(Point a, Point b) {
    return (a.x - b.x) * (a.x - b.x) + (a.z - b.z) * (a.z - b.z);
}
std::string trim(std::string text) {
    auto first = text.find_first_not_of(" \r\n\t");
    auto last = text.find_last_not_of(" \r\n\t");
    return first == std::string::npos ? "" : text.substr(first, last - first + 1);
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
    std::map<int, int> costs{{start, 0}}, parents;
    std::set<int> closed;
    pending.push({0, start});
    while (!pending.empty()) {
        auto [priority, current] = pending.top();
        (void)priority;
        pending.pop();
        if (!closed.insert(current).second)
            continue;
        if (current == end) {
            std::vector<Point> points{to};
            for (int node = parents.at(end); node != start; node = parents.at(node))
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
                if (closed.contains(next))
                    continue;
                int cost = costs[current] + (dx != 0 && dz != 0 ? 14 : 10);
                if (costs.contains(next) && costs[next] <= cost)
                    continue;
                auto destination = next == end ? to : grid_->center(cx + dx, cz + dz);
                bool covered;
                if (current == start || next == end)
                    covered = surface_covers(at, destination);
                else {
                    auto edge = std::pair{current, next};
                    if (!edges_.contains(edge))
                        edges_[edge] = surface_covers(at, destination);
                    covered = edges_[edge];
                }
                if (!covered)
                    continue;
                costs[next] = cost;
                parents[next] = current;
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
    std::vector<Point> candidates;
    for (int row = 0; row < grid_->rows; ++row)
        for (int column = 0; column < grid_->columns; ++column) {
            auto center = grid_->center(column, row);
            if (grid_->open(column, row) && squared(center, target) <= radius * radius)
                candidates.push_back(center);
        }
    std::stable_sort(candidates.begin(), candidates.end(),
                     [&](Point a, Point b) { return squared(a, from) < squared(b, from); });
    for (auto center : candidates)
        if (auto path = route(from, center, height))
            return path;
    return {};
}
std::shared_ptr<Navigation> Navigation::load(const std::filesystem::path &resource, int scene, bool sea) {
    auto scene_path = resolve_case(resource, "ini/scenes/" + std::to_string(scene) + ".ini");
    std::ifstream input(scene_path);
    std::string line, model_path;
    std::map<std::string, std::string> models;
    while (std::getline(input, line)) {
        auto equal = line.find('=');
        if (equal == std::string::npos)
            continue;
        auto key = lower(trim(line.substr(0, equal))),
             value = trim(line.substr(equal + 1).substr(0, line.substr(equal + 1).find(';')));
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
    return std::make_shared<Navigation>(surface, grid, areas);
}
} // namespace vco::game
