#pragma once
#include "vco/game/navigation.hpp"
#include <cmath>
namespace vco::game {
struct LinkArea {
    Point center;
    float radius;
    float distance(Point p) const {
        return std::hypot(p.x - center.x, p.z - center.z);
    }
    bool covers(Point p) const {
        return radius > 0 && distance(p) <= radius;
    }
    std::optional<float> entry(Point from, Point to) const {
        if (radius <= 0)
            return {};
        double dx = to.x - from.x, dz = to.z - from.z, ox = from.x - center.x, oz = from.z - center.z;
        double a = dx * dx + dz * dz, c = ox * ox + oz * oz - radius * radius;
        if (c <= 0)
            return 0;
        if (a <= 1e-12)
            return {};
        double b = ox * dx + oz * dz, discriminant = b * b - a * c;
        if (discriminant < 0)
            return {};
        double fraction = (-b - std::sqrt(discriminant)) / a;
        return fraction >= 0 && fraction <= 1 ? std::optional<float>(fraction) : std::nullopt;
    }
};
inline const Json *first_link(const Json &links, int scene, Point from, Point to) {
    const Json *found = nullptr;
    float first = 2;
    for (auto &link : links["Links"]) {
        if (link["Scene"] != scene)
            continue;
        LinkArea area{{link["X"], link["Z"]}, link["Radius"]};
        if (area.covers(from))
            continue;
        auto entry = area.entry(from, to);
        if (entry && *entry < first) {
            first = *entry;
            found = &link;
        }
    }
    return found;
}
} // namespace vco::game
