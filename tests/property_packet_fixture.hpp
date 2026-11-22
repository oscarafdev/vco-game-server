#pragma once
#include "vco/protocol/packets.hpp"
// Decode actual wire values through the beta property schema, independently of the writer.
inline vco::Json property_values(vco::protocol::Reader &reader, const vco::Json &definitions) {
    vco::Json result = vco::Json::object();
    int count = reader.u16();
    for (int i = 0; i < count; ++i) {
        auto &definition = definitions.at(reader.u16());
        auto type = definition.at("Type").get<std::string>();
        vco::Json value;
        if (type == "String") {
            auto size = reader.u8();
            value = vco::protocol::utf8(reader.take(size));
        } else if (type == "LongString") {
            auto size = reader.u16();
            value = vco::protocol::utf8(reader.take(size));
        } else if (type == "Float")
            value = reader.f32();
        else if (type == "U8")
            value = reader.u8();
        else if (type == "U16")
            value = reader.u16();
        else if (type == "U32")
            value = reader.u32();
        else
            throw std::runtime_error("Unknown native property in fixture");
        result[definition.at("Name").get<std::string>()] = value;
    }
    if (reader.position != reader.data.size())
        throw std::runtime_error("Trailing bytes in native property packet");
    return result;
}
