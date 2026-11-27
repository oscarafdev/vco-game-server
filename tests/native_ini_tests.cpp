#include "vco/game/data.hpp"
#include "vco/game/native_ini.hpp"
#include "vco/protocol/codec.hpp"
#include <array>

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
struct IniFixture {
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("vco-ini-" + vco::game::uuid());
    ~IniFixture() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
    void write(const vco::Bytes &bytes) const {
        std::ofstream output(path, std::ios::binary);
        output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        if (!output)
            throw std::runtime_error("Cannot write native INI fixture");
    }
};
} // namespace

void native_ini_tests() {
    using namespace vco;
    using namespace vco::game;
    using protocol::Writer;
    // Original binary format: two section records, five key records, shared
    // string pool. Flags have negative value offsets; duplicate keys retain order.
    const auto binary = Writer()
                            .raw(std::array<std::uint8_t, 8>{0x5a, 4, 1, 4, 3, 7, 7, 7})
                            .u16(0)
                            .u32(24)
                            .u32(0xffffffff)
                            .u32(0)
                            .u32(2)
                            .u32(11)
                            .u32(2)
                            .u32(3)
                            .u32(40)
                            .u32(0)
                            .u32(0xffffffff)
                            .u32(7)
                            .u32(0xffffffff)
                            .u32(18)
                            .u32(27)
                            .u32(38)
                            .u32(48)
                            .u32(18)
                            .u32(54)
                            .u32(60)
                            .cstring("ISLAND")
                            .cstring("SEA")
                            .cstring("MODEL1")
                            .cstring("FILENAME")
                            .cstring("walk_patch")
                            .cstring("MODELPATH")
                            .cstring("scene")
                            .cstring("again")
                            .data;
    IniFixture fixture;
    fixture.write(binary);
    const auto sections = read_native_ini(fixture.path);
    check(sections.size() == 2 && sections[0].name.empty() && sections[1].name == "MODEL1" &&
              sections[1].entries.size() == 3 && sections[1].entries[0].second == "walk_patch" &&
              sections[1].entries[2].second == "again",
          "Binary INI retains sections, flags and duplicate entry order");
    const auto header = ini_header(fixture.path), model = ini_section(fixture.path, "model1");
    check(header.contains("sea") && header.contains("island") && model.at("filename") == "again" &&
              model.at("modelpath") == "scene",
          "Existing case-insensitive INI consumers receive binary resource fields");

    const std::string plain = "\xef\xbb\xbfISLAND\r\nSEA\r\n[MODEL1]\r\nFILENAME=walk_patch\r\n"
                              "MODELPATH=scene\r\nFILENAME=again ; comment\r\n// comment\r\n";
    fixture.write(Bytes(plain.begin(), plain.end()));
    check(ini_header(fixture.path) == header && ini_section(fixture.path, "MODEL1") == model,
          "Equivalent original text and binary resources expose identical values");
    for (std::size_t length = 8; length < binary.size(); ++length) {
        fixture.write(Bytes(binary.begin(), binary.begin() + length));
        bool refused = false;
        try {
            (void)read_native_ini(fixture.path);
        } catch (const std::exception &) {
            refused = true;
        }
        check(refused, "Truncated declared binary INI is never treated as text or read beyond bounds");
    }
    for (const auto offset : {14u + 4, 14u + 24 + 4, 14u + 24 + 4 + 40}) {
        auto corrupt = binary;
        for (int i = 0; i < 4; ++i)
            corrupt[offset + i] = 0x7f;
        fixture.write(corrupt);
        bool refused = false;
        try {
            (void)read_native_ini(fixture.path);
        } catch (const std::exception &) {
            refused = true;
        }
        check(refused, "Corrupt section, string and pool bounds are rejected");
    }
    std::cout << "PASS original text/binary INI parity, ordered duplicates and malformed resource bounds\n";
}
