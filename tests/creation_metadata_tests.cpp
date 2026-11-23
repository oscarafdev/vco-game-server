#include "vco/protocol/packets.hpp"
#include <array>
#include <stdexcept>

void creation_metadata_tests() {
    using namespace vco;
    const auto creation = read_json("data/game/creation.json");
    const auto packet = protocol::create_info(creation);
    protocol::Reader reader(packet);
    if (reader.u16() != 0x1a)
        throw std::runtime_error("Native character creation packet identity");
    reader.u32(); // Initial skill points.
    const auto roles = reader.u32(), faces = reader.u32(), bodies = reader.u32();
    const auto skills = reader.u32(), cities = reader.u32();
    reader.take((roles + faces + bodies + skills) * 8);
    // Original city.ini [Other_00000198], name/description key pairs in map order.
    constexpr std::array<std::array<unsigned, 2>, 10> expected{
        {{3, 4}, {5, 6}, {7, 8}, {9, 10}, {11, 12}, {13, 14}, {15, 16}, {17, 18}, {21, 22}, {23, 24}}};
    if (cities != expected.size())
        throw std::runtime_error("Original birthplace map retains its city count");
    for (const auto &city : expected)
        if (reader.u32() != city[0] || reader.u32() != city[1])
            throw std::runtime_error("Birthplace names retain their original native description keys");
    if (reader.position != packet.size())
        throw std::runtime_error("Creation metadata contains no trailing fields");
}
