#include "dialogue_packet_fixture.hpp"
#include "game_fixture.hpp"
#include "property_packet_fixture.hpp"
#include "vco/game/native_dialogue_resources.hpp"
#include "vco/game/player.hpp"
#include <functional>
namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace
void native_dialogue_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = game_fixture_settings();
    Data data(config);
    auto npc = std::find_if(data.npcs.begin(), data.npcs.end(),
                            [](const Json &entry) { return entry.at("Id") == 120; });
    check(npc != data.npcs.end(), "Original Docker fixture exists");
    npc->at("ChatSet") = "npc00001";
    (*npc)["GreetingResourceKey"] = "11";
    npc->at("Options") = Json::array(
        {{{"Action", "Bye"}, {"ResourceKey", "-45099"}}, {{"Action", "Quests"}, {"Text", "Work"}}});
    auto resource = config.at("ResourcePath").get<std::string>();
    if (std::getenv("VCO_RESOURCE_PATH"))
        validate_dialogue_resources(data.npcs, resource);
    Player p(data, "dialogue-session");
    auto record = data.character_defaults;
    record["Name"] = "DialogueFixture";
    record["Scene"] = 1024002;
    record["Position"] = {npc->at("X"), npc->at("Y"), npc->at("Z")};
    p.document = {{"Characters", Json::array({record})}};
    p.begin();
    int money = p.character().at("Money");
    p.talk(120);
    auto definitions = read_json("data/game/properties.json");
    int profile = -1, dialogue = -1;
    for (std::size_t i = 0; i < p.output.size(); ++i) {
        protocol::Reader reader(p.output[i]);
        int id = reader.u16();
        if (id == 13 && reader.u32() == 120) {
            auto values = property_values(reader, definitions);
            if (values.value("ChatSet", std::string{}) == "npc00001")
                profile = i;
        }
        if (id == 0x16)
            dialogue = i;
    }
    check(profile >= 0 && dialogue > profile,
          "Original NPC receives string ChatSet before its resource dialogue");
    auto entries = dialogue_entries(p.output.at(dialogue));
    check(entries[0] == Json::array({5, 0, "11"}),
          "Greeting transmits its native resource key without duplicated English content");
    check(std::find(entries.begin(), entries.end(), Json::array({6, 3, "-45099"})) != entries.end(),
          "Signed native key outside Int16 remains separate from unsigned action command");
    check(std::find(entries.begin(), entries.end(), Json::array({2, 8, "¿Tienes trabajo para mí?"})) !=
              entries.end(),
          "Native resource entries coexist with original direct Spanish options");
    p.choose_option(120, 3);
    check(p.talking == 0 && p.character().at("Money") == money,
          "Resource presentation preserves existing actions and grants no rewards");
    auto reject = [&](const std::function<void()> &action) {
        bool failed = false;
        try {
            action();
        } catch (const std::exception &) {
            failed = true;
        }
        check(failed, "Invalid original native dialogue binding must be rejected");
    };
    (*npc)["ChatSet"] = "";
    reject([&] { validate_dialogue_resources(Json::array({*npc}), resource); });
    (*npc)["ChatSet"] = "../npc00001";
    reject([&] { validate_dialogue_resources(Json::array({*npc}), resource); });
    (*npc)["ChatSet"] = "missing-profile";
    reject([&] { validate_dialogue_resources(Json::array({*npc}), resource); });
    if (std::getenv("VCO_RESOURCE_PATH")) {
        (*npc)["ChatSet"] = "npc00001";
        (*npc)["GreetingResourceKey"] = "2147483647";
        reject([&] { validate_dialogue_resources(Json::array({*npc}), resource); });
    }
    for (const std::string key : {"11|unverified", "2147483648", "-2147483649", "+-1", " 11", "11 ", "+", ""})
        reject([&] { native_dialogue_text(key); });
    for (const std::string key : {"-2147483648", "2147483647", "+11", "-0", "00011"})
        check(native_dialogue_text(key) == Json::array({5, 0, key}),
              "Native signed 32-bit key syntax is preserved verbatim");
    std::cout << "PASS original native dialogue: ChatSet before text, signed resource keys, independent "
                 "commands, direct Spanish options and invalid profile/key refusal\n";
}
