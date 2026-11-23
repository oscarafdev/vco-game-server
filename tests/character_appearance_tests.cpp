#include "game_fixture.hpp"
#include "persistence_fixture.hpp"
#include "vco/game/character_appearance.hpp"
#include "vco/protocol/packets.hpp"
#include <array>

namespace {
void check(bool value, const char *message) {
    if (!value)
        throw std::runtime_error(message);
}
} // namespace

void character_appearance_tests() {
    using namespace vco;
    using namespace vco::game;
    Data data(game_fixture_settings());
    // Native portraits alternate within both ethnic groups; they are not grouped by sex.
    constexpr std::array female_faces{3101002, 3101004, 3101006, 3101008, 3102002, 3102004, 3102006};
    for (const auto &entry : data.creation["Faces"]) {
        int face = entry["Id"];
        bool female = std::find(female_faces.begin(), female_faces.end(), face) != female_faces.end();
        check(entry["Sex"] == (female ? 1 : 0), "Native portrait sex classification");
        Json c = {{"Name", "Appearance"}, {"Face", face}, {"Role", 3001001}, {"Body", 3401001}};
        normalize_character_appearance(c, data.creation);
        check(c["Face"] == face && c["Role"] == (female ? 3001002 : 3001001) &&
                  c["Body"] == (female ? 3401002 : 3401001),
              "Every selected face receives a compatible native rig and base body");
        check(!normalize_character_appearance(c, data.creation), "Appearance repair is idempotent");
    }
    Json record = {{"Name", "Appearance"},
                   {"Face", 3101004},
                   {"Role", 3001001},
                   {"Body", 3401001},
                   {"Hair", 2},
                   {"HairColor", 5},
                   {"Money", 200},
                   {"Prologue", {{"Step", "Completed"}}},
                   {"FutureField", {{"preserved", true}}}};
    const auto before = record;
    auto selection = protocol::character_list(Json::array({record}), data.catalog, data.creation);
    protocol::Reader reader(selection);
    check(reader.seek(0x43).u32() == 3001002 && reader.u32() == 3101004 && reader.u32() == 3401002,
          "Selection packet repairs the legacy face/rig mismatch before world entry");
    check(record == before, "Selection projection does not mutate account state");
    normalize_character_appearance(record, data.creation);
    auto expected = before;
    expected["Role"] = 3001002;
    expected["Body"] = 3401002;
    check(record == expected, "Repair changes only incompatible appearance fields, preserving all progress");
    auto reopened = restart_database({{"Characters", Json::array({record})}});
    check(reopened["Characters"][0] == expected &&
              !normalize_character_appearance(reopened["Characters"][0], data.creation),
          "Corrected appearance and unchanged progress survive a SQLite restart");

    record["Body"] = 3402002;
    check(!normalize_character_appearance(record, data.creation), "Compatible alternate body is retained");
    record["Bags"] = {{"4", {{"1", {{"Name", "IDName00000651"}}}}}};
    auto look = data.appearance(record);
    check(look["BodyType"] == data.catalog["IDName00000651"]["WearModelF"],
          "Equipped body uses the female native rig rather than a body ID family heuristic");
    record["Face"] = 3102001;
    record["Role"] = 3001001;
    record["Body"] = 3402001;
    check(!normalize_character_appearance(record, data.creation), "Native 3402001 is a valid male body");
    look = data.appearance(record);
    check(look["BodyType"] == data.catalog["IDName00000651"]["WearModel"],
          "Male alternate body does not select female equipment");
    selection = protocol::character_list(Json::array({record}), data.catalog, data.creation);
    check(protocol::Reader(selection).seek(0x4b).u32() == look["BodyType"],
          "Selection and world use the same equipment sex");
    std::cout
        << "PASS native face/rig/body compatibility, equipment projection and durable appearance repair\n";
}
