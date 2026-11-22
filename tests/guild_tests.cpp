#include "persistence_fixture.hpp"
#include "vco/social/guild_engine.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void guild_tests() {
    using namespace vco;
    using namespace vco::social;
    auto contracts = read_json("data/contracts/guild.json");
    auto fixtures = read_json("data/contracts/guild-fixtures.json");
    int count = 0;
    for (auto &fixture : fixtures) {
        auto rules = contracts;
        rules["Rules"] = fixture["rules"];
        auto document = fixture["before"];
        GuildEngine engine(document, rules, fixture["context"]);
        auto result = engine.execute(fixture["words"].get<std::vector<std::string>>());
        if (!result.handled || result.fee != fixture["fee"] || document != fixture["after"])
            throw std::runtime_error("Original C# guild transition " + std::to_string(count) + " " +
                                     fixture["words"].dump() + " fee=" + std::to_string(result.fee) +
                                     " expected=" + fixture["fee"].dump() +
                                     " difference=" + Json::diff(fixture["after"], document).dump());
        ++count;
    }
    auto context = fixtures[1]["context"];
    context["TeamLeader"] = true;
    context["Supporters"] = Json::array({"Supporter1", "Supporter2", "Supporter3", "Supporter4"});
    Json document = {
        {"Characters", Json::array()}, {"Guilds", Json::array()}, {"KeepUnknown", {{"Nested", 17}}}};
    auto before = document;
    auto no_support = context;
    no_support["TeamLeader"] = false;
    GuildEngine denied(document, contracts, no_support);
    check(!denied.founding_obstacle().empty() &&
              denied.execute({"CreateCons", "Paridad", "0", "Ley"}).fee == 0 && document == before,
          "Founding without the original team support leaves both guild state and fee untouched");
    GuildEngine allowed(document, contracts, context);
    auto created = allowed.execute({"CreateCons", "Paridad", "0", "Ley"});
    check(created.fee == 100000 && created.consume_founding && document["Guilds"][0]["Members"].size() == 1 &&
              document["Guilds"][0]["Members"][0]["Name"] == context["Profile"]["Name"],
          "The original four supporters authorize founding but do not become guild members automatically");
    check(document["KeepUnknown"] == before["KeepUnknown"],
          "Guild commands preserve unrelated future document fields");
    auto accented = document;
    accented["Guilds"][0]["Name"] = "ÁGUILAS";
    auto other = context;
    other["Profile"]["Name"] = "OtherFounder";
    auto unchanged_accented = accented;
    GuildEngine duplicate(accented, contracts, other);
    auto refused = duplicate.execute({"CreateCons", "águilas", "0", "Ley"});
    check(refused.fee == 0 && accented == unchanged_accented,
          "Original OrdinalIgnoreCase guild lookup refuses accented-case duplicates before charging founder "
          "money");
    check(protocol::equal_text("Ñavegantes_ÀÉØÐ", "ñAVEGANTES_àéøð") && !protocol::equal_text("×", "÷") &&
              !protocol::equal_text("ß", "ss") && !protocol::equal_text("Águilas", "Aguilas") &&
              !protocol::equal_text("中", "文"),
          "Native Latin1 case folding preserves accents, symbols and unrelated non-Latin1 names without "
          "lossy substitution");
    auto recovered = restart_database(document);
    check(recovered == document,
          "Guild administration document round-trips unknown fields through a real SQLite restart");
    auto role = fixtures[10]["before"];
    role["Characters"] = Json::array();
    auto first = role["Guilds"][0]["Members"][0]["Contribution"].get<int>();
    role["Guilds"][0]["Members"][1]["Contribution"] = 2147483647;
    auto unchanged = role;
    GuildEngine bounded(role, contracts, fixtures[9]["context"]);
    bounded.execute({"TransferConsProffer", "GuildBob", std::to_string(first)});
    check(role == unchanged, "Contribution overflow refuses the whole transfer before debiting its sender");
    auto untouched = role;
    auto unavailable = bounded.execute({"ChangeConsWarState"});
    check(unavailable.handled && unavailable.fee == 0 && role == untouched && !unavailable.messages.empty(),
          "Source-unavailable guild battles stay unavailable without inventing combat or rewards");
    auto malformed = bounded.execute({"SetConsDuty", "GuildBob", "not-a-number"});
    check(!malformed.handled && role == untouched, "Malformed guild command cannot mutate durable state");
    std::cout << "PASS " << count
              << " original C# guild state transitions, founder rules, roles, departments, diplomacy, caps "
                 "and SQLite restart\n";
}
