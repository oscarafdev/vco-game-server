#include "vco/game/navigation.hpp"
#include <cmath>
#include <queue>
#include <set>
namespace vco::game {
namespace {
Point subtract(Point a, Point b) {
    return {a.x - b.x, a.z - b.z};
}
double cross(Point a, Point b) {
    return double(a.x) * b.z - double(a.z) * b.x;
}
double dot(Point a, Point b) {
    return double(a.x) * b.x + double(a.z) * b.z;
}
Point xz(Vec3 a) {
    return {a.x, a.z};
}
float distance(Point a, Point b) {
    return std::hypot(a.x - b.x, a.z - b.z);
}
bool finite(Point p) {
    return std::isfinite(p.x) && std::isfinite(p.z);
}
} // namespace
bool Portal::crossing(Point from, Point to, double &enter, double &exit) const {
    constexpr double epsilon = 1e-7;
    auto direction = subtract(to, from), edge = subtract(b, a), offset = subtract(a, from);
    double denominator = cross(direction, edge);
    enter = exit = 0;
    if (std::abs(denominator) > 1e-12) {
        double route = cross(offset, edge) / denominator, along = cross(offset, direction) / denominator;
        if (route < -epsilon || route > 1 + epsilon || along < -epsilon || along > 1 + epsilon)
            return false;
        enter = exit = std::clamp(route, 0.0, 1.0);
        return true;
    }
    if (std::abs(cross(offset, direction)) > epsilon)
        return false;
    double squared = dot(direction, direction);
    if (squared <= 1e-12)
        return false;
    double first = dot(subtract(a, from), direction) / squared,
           last = dot(subtract(b, from), direction) / squared;
    enter = std::max(0.0, std::min(first, last));
    exit = std::min(1.0, std::max(first, last));
    return enter <= exit + epsilon;
}
Surface::Surface(std::vector<Triangle> faces) {
    if (vertices_.empty())
        for (auto &face : faces)
            for (auto vertex : {face.a, face.b, face.c})
                vertices_.push_back(vertex);
    for (auto &face : faces)
        if (std::abs(cross(subtract(xz(face.b), xz(face.a)), subtract(xz(face.c), xz(face.a)))) > 1e-8)
            faces_.push_back(face);
    neighbours_.resize(faces_.size());
    using Edge = std::array<float, 6>;
    std::map<Edge, std::vector<int>> edges;
    for (std::size_t i = 0; i < faces_.size(); ++i) {
        auto face = faces_[i];
        centers_.push_back({(face.a.x + face.b.x + face.c.x) / 3, (face.a.z + face.b.z + face.c.z) / 3});
        for (auto [a, b] :
             std::array<std::pair<Vec3, Vec3>, 3>{{{face.a, face.b}, {face.b, face.c}, {face.c, face.a}}}) {
            Edge key{a.x, a.y, a.z, b.x, b.y, b.z}, reverse{b.x, b.y, b.z, a.x, a.y, a.z};
            Portal portal{xz(a), xz(b)};
            for (auto candidate : {reverse, key})
                if (auto found = edges.find(candidate); found != edges.end())
                    for (int other : found->second) {
                        neighbours_[i].push_back({other, portal});
                        neighbours_[other].push_back({int(i), portal});
                    }
            edges[key].push_back(i);
        }
    }
}
std::shared_ptr<Surface> Surface::load(const std::filesystem::path &path) {
    std::ifstream input(path, std::ios::binary);
    if (!input)
        return {};
    Bytes data{std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
    auto slice = [&](std::size_t offset, std::size_t size) {
        if (offset > data.size() || size > data.size() - offset)
            throw std::runtime_error("Truncated GM");
        return std::span(data).subspan(offset, size);
    };
    auto count = [&](std::size_t offset) {
        auto n = protocol::Reader(slice(offset, 4)).u32();
        if (n > 2147483647)
            throw std::runtime_error("Negative GM count");
        return std::size_t(n);
    };
    auto number = [&](std::size_t offset) { return protocol::Reader(slice(offset, 4)).f32(); };
    slice(0, 0x48);
    auto objects = count(32), triangles = count(36), buffers = count(40);
    auto objects_at =
        0x48 + count(8) + 4 * count(12) + 4 * count(16) + 56 * count(20) + 60 * count(24) + 108 * count(28);
    auto triangles_at = objects_at + 104 * objects, buffers_at = triangles_at + 6 * triangles,
         vertices_at = buffers_at + 8 * buffers;
    slice(objects_at, 104 * objects);
    slice(triangles_at, 6 * triangles);
    slice(buffers_at, 8 * buffers);
    std::vector<Vec3> vertices;
    std::vector<std::size_t> bases, sizes;
    for (std::size_t i = 0; i < buffers; ++i) {
        auto type = count(buffers_at + 8 * i), bytes = count(buffers_at + 8 * i + 4);
        if (type > 4)
            throw std::runtime_error("Unsupported GM type");
        auto stride = type == 4 ? 44 : 36 + 8 * type;
        if (bytes % stride)
            throw std::runtime_error("Invalid GM stride");
        slice(vertices_at, bytes);
        bases.push_back(vertices.size());
        sizes.push_back(bytes / stride);
        for (std::size_t j = 0; j < bytes / stride; ++j) {
            auto at = vertices_at + j * stride;
            Vec3 vertex{number(at), number(at + 4), number(at + 8)};
            if (!std::isfinite(vertex.x) || !std::isfinite(vertex.y) || !std::isfinite(vertex.z))
                throw std::runtime_error("Nonfinite GM vertex");
            vertices.push_back(vertex);
        }
        vertices_at += bytes;
    }
    std::vector<Triangle> faces;
    for (std::size_t i = 0; i < objects; ++i) {
        auto at = objects_at + 104 * i + 28;
        auto buffer = count(at), total = count(at + 4), first = count(at + 8), vertex_count = count(at + 12),
             first_vertex = count(at + 16);
        if (buffer >= buffers || first + total > triangles || first_vertex + vertex_count > sizes[buffer])
            throw std::runtime_error("GM object outside buffer");
        for (std::size_t j = 0; j < total; ++j) {
            auto offset = triangles_at + (first + j) * 6;
            std::array<Vec3, 3> points;
            for (int corner = 0; corner < 3; ++corner) {
                auto index = protocol::Reader(slice(offset + corner * 2, 2)).u16();
                if (index >= vertex_count)
                    throw std::runtime_error("GM triangle outside object");
                points[corner] = vertices[bases[buffer] + first_vertex + index];
            }
            faces.push_back({points[0], points[1], points[2]});
        }
    }
    auto surface = std::make_shared<Surface>(std::move(faces));
    surface->vertices_ = std::move(vertices);
    return surface;
}
std::optional<Vec3> Surface::spawn() const {
    if (vertices_.size() < 3)
        return {};
    std::vector<float> xs, zs;
    for (auto v : vertices_) {
        xs.push_back(v.x);
        zs.push_back(v.z);
    }
    std::sort(xs.begin(), xs.end());
    std::sort(zs.begin(), zs.end());
    auto middle = Point{xs[xs.size() / 2], zs[zs.size() / 2]};
    auto squared = [&](Vec3 v) {
        return (v.x - middle.x) * (v.x - middle.x) + (v.z - middle.z) * (v.z - middle.z);
    };
    return *std::min_element(vertices_.begin(), vertices_.end(),
                             [&](Vec3 a, Vec3 b) { return squared(a) < squared(b); });
}
std::optional<Vec3> Surface::nearest_center(Point at, float minimum_distance) const {
    if (!finite(at) || !std::isfinite(minimum_distance) || minimum_distance < 0)
        return {};
    std::optional<Vec3> result;
    float best = std::numeric_limits<float>::infinity();
    for (auto &face : faces_) {
        Vec3 center{(face.a.x + face.b.x + face.c.x) / 3, (face.a.y + face.b.y + face.c.y) / 3,
                    (face.a.z + face.b.z + face.c.z) / 3};
        float dx = center.x - at.x, dz = center.z - at.z, squared = dx * dx + dz * dz;
        if (squared <= minimum_distance * minimum_distance || squared >= best)
            continue;
        best = squared;
        result = center;
    }
    return result;
}
std::array<double, 3> Surface::barycentric(int face, Point at) const {
    auto t = faces_.at(face);
    auto a = xz(t.a), b = xz(t.b), c = xz(t.c);
    double denominator = cross(subtract(b, a), subtract(c, a));
    double v = cross(subtract(at, a), subtract(c, a)) / denominator,
           w = cross(subtract(b, a), subtract(at, a)) / denominator;
    return {1 - v - w, v, w};
}
int Surface::face_at(Point at, float height) const {
    int best = -1;
    double distance = std::numeric_limits<double>::infinity();
    for (std::size_t i = 0; i < faces_.size(); ++i) {
        auto weights = barycentric(i, at);
        if (*std::min_element(weights.begin(), weights.end()) < -1e-6)
            continue;
        auto t = faces_[i];
        double d = std::abs(weights[0] * t.a.y + weights[1] * t.b.y + weights[2] * t.c.y - height);
        if (d >= distance)
            continue;
        distance = d;
        best = i;
    }
    return best;
}
std::optional<float> Surface::height(Point point) const {
    if (!finite(point))
        return {};
    std::optional<float> highest;
    for (std::size_t i = 0; i < faces_.size(); ++i) {
        auto weights = barycentric(i, point);
        if (*std::min_element(weights.begin(), weights.end()) < -1e-6)
            continue;
        auto t = faces_[i];
        float h = weights[0] * t.a.y + weights[1] * t.b.y + weights[2] * t.c.y;
        if (h < -1000 || h > 1000 || (highest && h <= *highest))
            continue;
        highest = h;
    }
    return highest;
}
bool Surface::covers(Point from, Point to, float height) const {
    return finite(from) && finite(to) && std::isfinite(height) && covers(from, to, face_at(from, height));
}
bool Surface::covers(Point from, Point to, int start) const {
    if (start < 0)
        return false;
    using Interval = std::pair<double, double>;
    std::map<int, Interval> intervals;
    std::map<int, double> reached{{start, 0}};
    std::priority_queue<std::pair<double, int>, std::vector<std::pair<double, int>>, std::greater<>> pending;
    pending.push({0, start});
    auto interval = [&](int face) {
        auto found = intervals.find(face);
        if (found != intervals.end())
            return found->second;
        auto a = barycentric(face, from), b = barycentric(face, to);
        double enter = 0, exit = 1;
        for (int i = 0; i < 3; ++i) {
            double delta = b[i] - a[i];
            if (std::abs(delta) < 1e-12) {
                if (a[i] < -1e-7) {
                    enter = 1;
                    exit = 0;
                    break;
                }
            } else if (delta > 0)
                enter = std::max(enter, (-1e-7 - a[i]) / delta);
            else
                exit = std::min(exit, (-1e-7 - a[i]) / delta);
        }
        return intervals[face] = Interval{enter, exit};
    };
    while (!pending.empty()) {
        auto [entry, face] = pending.top();
        pending.pop();
        if (entry > reached[face])
            continue;
        auto current = interval(face);
        if (current.first > current.second)
            continue;
        if (current.second >= 1 - 1e-7)
            return true;
        for (auto &[other, portal] : neighbours_[face]) {
            auto next = interval(other);
            double edge_enter, edge_exit;
            if (next.first > next.second || !portal.crossing(from, to, edge_enter, edge_exit))
                continue;
            double at = std::max({entry, edge_enter, current.first, next.first}),
                   until = std::min({edge_exit, current.second, next.second});
            if (at > until + 1e-7 || (reached.contains(other) && reached[other] <= at))
                continue;
            reached[other] = at;
            pending.push({at, other});
        }
    }
    return false;
}
std::optional<std::vector<Point>> Surface::route(Point from, Point to, float height) const {
    if (!finite(from) || !finite(to) || !std::isfinite(height))
        return {};
    int start = face_at(from, height), end = face_at(to, height);
    if (start < 0 || end < 0)
        return {};
    if (covers(from, to, start))
        return std::vector<Point>{to};
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> pending;
    std::map<int, float> costs{{start, 0}};
    std::map<int, std::pair<int, Point>> parents;
    pending.push({0, start});
    while (!pending.empty()) {
        auto [priority, current] = pending.top();
        (void)priority;
        pending.pop();
        if (current == end) {
            std::vector<Point> points{to};
            for (int face = end; face != start;) {
                auto parent = parents.at(face);
                points.push_back(parent.second);
                face = parent.first;
            }
            std::reverse(points.begin(), points.end());
            std::vector<Point> result;
            auto at = from;
            for (std::size_t i = 0; i < points.size();) {
                auto last = i;
                for (std::size_t j = i + 1; j < points.size(); ++j)
                    if (covers(at, points[j], face_at(at, height)))
                        last = j;
                result.push_back(points[last]);
                at = points[last];
                i = last + 1;
            }
            return result;
        }
        for (auto &[other, portal] : neighbours_[current]) {
            float cost = costs[current] + distance(centers_[current], centers_[other]);
            if (costs.contains(other) && costs[other] <= cost)
                continue;
            costs[other] = cost;
            parents[other] = {current, {(portal.a.x + portal.b.x) / 2, (portal.a.z + portal.b.z) / 2}};
            pending.push({cost + distance(centers_[other], centers_[end]), other});
        }
    }
    return {};
}
} // namespace vco::game
