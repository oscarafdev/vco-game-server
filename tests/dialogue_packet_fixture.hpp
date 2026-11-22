#pragma once
#include "vco/protocol/packets.hpp"
inline vco::Json dialogue_entries(const vco::Bytes &packet) {
    vco::protocol::Reader reader(packet);
    if (reader.u16() != 0x16)
        throw std::runtime_error("Expected original NPC dialogue packet");
    reader.seek(10);
    int count = reader.u8();
    auto result = vco::Json::array();
    for (int i = 0; i < count; ++i) {
        int kind = reader.u8(), command = reader.u16(), size = reader.u16();
        result.push_back({kind, command, vco::protocol::utf8(reader.take(size))});
    }
    if (reader.position + 6 != packet.size())
        throw std::runtime_error("Unexpected original dialogue footer size");
    return result;
}
