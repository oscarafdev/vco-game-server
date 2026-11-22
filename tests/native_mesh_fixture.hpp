#pragma once
#include "vco/game/navigation.hpp"
struct FixtureMeshObject {
    int buffer, triangles, first_triangle, vertices, first_vertex;
};
inline void fixture_bytes(vco::Bytes &bytes, std::size_t offset, const vco::Bytes &value) {
    if (offset > bytes.size() || value.size() > bytes.size() - offset)
        throw std::runtime_error("Native fixture write outside buffer");
    std::copy(value.begin(), value.end(), bytes.begin() + offset);
}
inline vco::Bytes native_walk_mesh(const std::vector<FixtureMeshObject> &objects,
                                   const std::vector<std::array<std::uint16_t, 3>> &triangles,
                                   const std::vector<std::vector<vco::game::Vec3>> &buffers) {
    using namespace vco;
    protocol::Writer out;
    out.zeros(72);
    fixture_bytes(out.data, 32,
                  protocol::Writer().u32(objects.size()).u32(triangles.size()).u32(buffers.size()).data);
    for (auto &object : objects) {
        auto start = out.data.size();
        out.zeros(104);
        fixture_bytes(out.data, start + 28,
                      protocol::Writer()
                          .u32(object.buffer)
                          .u32(object.triangles)
                          .u32(object.first_triangle)
                          .u32(object.vertices)
                          .u32(object.first_vertex)
                          .data);
    }
    for (auto &triangle : triangles)
        for (auto vertex : triangle)
            out.u16(vertex);
    for (auto &buffer : buffers)
        out.u32(0).u32(buffer.size() * 36);
    for (auto &buffer : buffers)
        for (auto &vertex : buffer)
            out.f32(vertex.x).f32(vertex.y).f32(vertex.z).zeros(24);
    return out.data;
}
