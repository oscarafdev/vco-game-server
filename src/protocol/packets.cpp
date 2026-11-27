#include "vco/protocol/packets.hpp"
#include "vco/game/character_appearance.hpp"
#include <algorithm>
#include <iomanip>
#include <sstream>
namespace vco::protocol {
namespace {
void append_profile_contract(Json &definitions, const Json &extra, std::initializer_list<const char *> keys) {
    for (const auto &entry : extra) {
        const bool duplicate = std::any_of(definitions.begin(), definitions.end(), [&](const Json &existing) {
            return std::any_of(keys.begin(), keys.end(),
                               [&](const char *key) { return existing.at(key) == entry.at(key); });
        });
        if (duplicate)
            throw std::runtime_error("Client-profile contract identifier or name collision");
        definitions.push_back(entry);
    }
}
} // namespace
Bytes play_action(int object, int action, bool attack) {
    return Writer(attack ? 0x12 : 0x11).u32(object).u16(action).zeros(8).data;
}
Bytes floating_text(int object, const std::string &text, std::uint32_t color, const std::string &effect,
                    float x, float y, float z) {
    std::ostringstream message;
    message.imbue(std::locale::classic());
    message << "3DA\ninfo " << text << "\ncolo " << std::hex << std::setw(6) << std::setfill('0')
            << (color & 0xffffff) << std::dec << "\n";
    if (!effect.empty())
        message << "weff " << effect << "\nx " << std::fixed << std::setprecision(2) << x << "\ny " << y
                << "\nz " << z << "\n";
    return script(message.str(), object);
}
Bytes dialogue(int object, const Json &entries) {
    Writer writer(0x16);
    writer.u32(object).u32(0).u8(std::min<std::size_t>(255, entries.size()));
    for (auto &entry : entries) {
        auto text = latin1(entry[2]);
        writer.u8(entry[0])
            .u16(entry[1])
            .u16(text.size())
            .raw({reinterpret_cast<const std::uint8_t *>(text.data()), text.size()});
    }
    return writer.u8(0).u16(0).u16(0).u8(0).data;
}
Packets::Packets(const std::filesystem::path &data, ClientVariant variant)
    : definitions_(read_json(data / "game/properties.json")),
      tables_(read_json(data / "contracts/tables.json")) {
    if (variant == ClientVariant::BountyBay) {
        append_profile_contract(definitions_, read_json(data / "contracts/bbo-properties.json"), {"Name"});
        append_profile_contract(tables_, read_json(data / "contracts/bbo-tables.json"), {"Id", "Name"});
    }
    for (std::size_t i = 0; i < definitions_.size(); ++i)
        indices_[definitions_[i]["Name"]] = i;
}
void Packets::value(Writer &w, const std::string &type, const Json &v) const {
    if (type == "String")
        w.short_string(v.is_string() ? v.get<std::string>() : v.dump());
    else if (type == "LongString")
        w.long_string(v.is_string() ? v.get<std::string>() : v.dump());
    else if (type == "Float")
        w.f32(v.get<float>());
    else {
        auto number = v.is_number_unsigned() ? v.get<std::uint64_t>()
                                             : static_cast<std::uint64_t>(v.get<std::int64_t>());
        if (type == "U8")
            w.u8(number);
        else if (type == "U16")
            w.u16(number);
        else
            w.u32(number);
    }
}
bool Packets::accepts(const std::string &name, const Json &value) const {
    auto found = indices_.find(name);
    if (found == indices_.end())
        return false;
    const auto &type = definitions_[found->second]["Type"];
    return type == "String" || type == "LongString" || value.is_number();
}
Json Packets::known(const Json &properties) const {
    Json result = Json::object();
    for (auto it = properties.begin(); it != properties.end(); ++it)
        if (has(it.key()))
            result[it.key()] = it.value();
    return result;
}
void Packets::values(Writer &w, const Json &properties) const {
    w.u16(properties.size());
    for (auto it = properties.begin(); it != properties.end(); ++it) {
        auto index = indices_.at(it.key());
        w.u16(index);
        value(w, definitions_[index]["Type"], it.value());
    }
}
Bytes Packets::property_definitions() const {
    Writer w(9);
    w.u16(definitions_.size());
    for (auto &item : definitions_) {
        const std::unordered_map<std::string, int> types{{"U8", 0},    {"U16", 1},    {"U32", 2},
                                                         {"Float", 3}, {"String", 4}, {"LongString", 5}};
        w.fixed(item["Name"], 16).u8(types.at(item["Type"]));
    }
    return w.data;
}
Bytes Packets::properties(int object, const Json &properties, bool own) const {
    Writer w(own ? 11 : 13);
    if (!own)
        w.u32(object);
    values(w, properties);
    return w.data;
}
static const Json &find_table(const Json &tables, const std::string &name) {
    auto found = std::find_if(tables.begin(), tables.end(), [&](auto &t) { return t["Name"] == name; });
    if (found == tables.end())
        throw std::invalid_argument("Unknown table " + name);
    return *found;
}
Bytes Packets::view_properties(int view, const Json &properties) const {
    Writer writer(0x1e);
    writer.u8(view);
    values(writer, properties);
    return writer.data;
}
Bytes Packets::table_create(const std::string &name) const {
    auto &t = find_table(tables_, name);
    Writer w(0x22);
    w.fixed(name, 16).u8(t["Id"]).u8(t["Columns"].size());
    const std::unordered_map<std::string, int> types{{"U8", 0},    {"U16", 1},    {"U32", 2},
                                                     {"Float", 3}, {"String", 4}, {"LongString", 5}};
    for (auto &c : t["Columns"])
        w.fixed(c["Name"], 16).u8(types.at(c["Type"]));
    return w.data;
}
Bytes Packets::table_rows(const std::string &name, const Json &rows) const {
    auto &t = find_table(tables_, name);
    Writer w(0x23);
    w.u8(t["Id"]).u16(rows.size());
    for (auto &row : rows)
        for (std::size_t i = 0; i < t["Columns"].size(); ++i)
            value(w, t["Columns"][i]["Type"], row.at(i));
    return w.data;
}
Bytes Packets::table_cell(const std::string &name, int row, int col, const Json &v) const {
    auto &t = find_table(tables_, name);
    Writer w(0x25);
    w.u8(t["Id"]).u16(1).u16(row).u8(col);
    value(w, t["Columns"].at(col)["Type"], v);
    return w.data;
}
Bytes Packets::table_clear(const std::string &name) const {
    return Writer(0x29).u8(find_table(tables_, name)["Id"]).data;
}
Bytes Packets::view_item(int view, int index, const Json &properties, bool update) const {
    Writer w(update ? 0x21 : 0x1f);
    w.u8(view);
    if (!update)
        w.u32(0);
    w.u32(index);
    values(w, properties);
    return w.data;
}
Bytes handshake() {
    Writer w(0x32);
    w.u32(0x11111111).u32(0x400).u32(0x22222222);
    for (int i = 0; i < 32; ++i)
        w.u8(i);
    return w.zeros(20).data;
}
Bytes verify_picture() {
    Writer w(0x31);
    w.u32(64).u32(20);
    for (int y = 0; y < 20; ++y)
        for (int x = 0; x < 64; ++x)
            w.u32((x / 4 + y / 4) % 2 ? 0x00ffd060 : 0x00203040);
    return w.data;
}
Bytes server_list(const Json &c) {
    return Writer(0x28)
        .u32(1)
        .fixed(c["ServerName"], 32)
        .u32(1)
        .fixed(c["PublicAddress"], 16)
        .u32(c["GamePort"])
        .data;
}
Bytes character_list(const Json &characters, const Json &catalog, const Json &creation,
                     ClientVariant variant) {
    const bool bbo = variant == ClientVariant::BountyBay;
    const std::size_t slot_offset = bbo ? 0x13b : 15;
    const std::size_t slot_stride = bbo ? 0x60 : 92;
    const auto count = std::min(characters.size(), character_slots(variant));
    Bytes out(bbo ? 0x2bb : 0x43 + 40 + 92, 0);
    auto write = [&](std::size_t offset, std::uint32_t v) {
        for (int j = 0; j < 4; ++j)
            out.at(offset + j) = v >> (j * 8);
    };
    out[0] = 1;
    write(2, 0xffffffff);
    write(6, 2145830400);
    if (bbo) {
        out[10] = count;
        write(11, 42);
    }
    for (std::size_t i = 0; i < count; ++i) {
        auto c = characters[i];
        game::normalize_character_appearance(c, creation);
        auto name = latin1(c.value("Name", std::string("Player")));
        const auto start = slot_offset + i * slot_stride;
        std::copy_n(name.begin(), std::min<std::size_t>(name.size(), 31), out.begin() + start);
        int body = c.value("Body", 3401001), color = 0, hat = 0, hat_color = 0;
        if (c.contains("Bags") && !c["Bags"].is_null() && c["Bags"].contains("4")) {
            for (auto &item : c["Bags"]["4"]) {
                auto key = item.value("Name", std::string{});
                if (!catalog.contains(key))
                    continue;
                auto &p = catalog[key];
                int model = p.value(game::female_character(c) ? "WearModelF" : "WearModel", 0);
                if (!model)
                    continue;
                auto prop = p.value("WearProp", std::string{});
                if (prop == "BodyType") {
                    body = model;
                    color = p.value("WearColor", 0);
                } else if (prop == "Hat") {
                    hat = model;
                    hat_color = p.value("WearColor", 0);
                }
            }
        }
        std::array<int, 10> look{
            c.value("Role", 3001001), c.value("Face", 3101001), body, color, hat, hat_color, 0, 0,
            c.value("HairColor", 0),  c.value("Hair", 0)};
        for (std::size_t j = 0; j < look.size(); ++j)
            write(start + 0x34 + 4 * j, look[j]);
    }
    return out;
}
Bytes create_info(const Json &c) {
    Writer w(0x1a);
    w.u32(c["Skills"].size())
        .u32(c["Roles"].size())
        .u32(c["Faces"].size())
        .u32(c["Bodies"].size())
        .u32(c["Skills"].size())
        .u32(c["Cities"].size());
    for (auto name : {"Roles", "Faces", "Bodies"})
        for (auto &item : c[name])
            w.u32(item["Id"]).u32(item["Sex"]);
    for (std::size_t i = 0; i < c["Skills"].size(); ++i)
        w.u32(i).u32(0);
    // Login.dll reads the second word's low byte as a key in native city.ini.
    for (const auto &city : c["Cities"])
        w.u32(city.at("Id")).u32(city.at("DescriptionKey"));
    return w.data;
}
Bytes script(const std::string &text, int object, int second) {
    return Writer(0x1b).u32(object).u32(second).cstring(text).data;
}
Bytes system_message(const std::string &text, int kind) {
    std::string line;
    for (char c : text) {
        if (c != '\r')
            line += c == '\n' || c == '\b' ? ' ' : c;
    }
    return Writer(0x15).u8(kind).cstring(line).data;
}
Bytes place(int object, float x, float y, float z, float dx, float dz, float speed, int heading,
            int destination_heading, int turn, int action) {
    return Writer(0x2a)
        .u32(object)
        .f32(x)
        .f32(y)
        .f32(z)
        .u16(heading)
        .f32(dx)
        .f32(dz)
        .u16(std::clamp(int(speed * 100), 0, 65535))
        .u16(destination_heading)
        .u16(std::clamp(turn, 0, 32767))
        .u16(action)
        .data;
}
Bytes move(int object, float x, float z, float speed, int heading, int turn, int action) {
    return Writer(0x2b)
        .u8(1)
        .u32(object)
        .f32(x)
        .f32(z)
        .u16(std::clamp(int(speed * 100), 0, 65535))
        .u16(heading)
        .u16(std::clamp(turn, 0, 32767))
        .u16(action)
        .data;
}
} // namespace vco::protocol
