#include "game_fixture.hpp"
#include "login_fixture.hpp"
#include "rpc_fixture.hpp"
#include "vco/game/player.hpp"
#include "vco/protocol/packets.hpp"
#include "vco/protocol/password.hpp"
#include "vco/security/password_verifier.hpp"
#include "vco/services/services.hpp"
#include <stdexcept>

namespace {
void check(bool condition, const char *reason) {
    if (!condition)
        throw std::runtime_error(reason);
}
} // namespace

void client_profile_tests() {
    using namespace vco;
    using namespace vco::protocol;
    for (const bool bbo : {false, true}) {
        auto config = game_fixture_settings();
        config["ClientProtocol"] = bbo ? "bbo" : "vco-beta";
        game::Data data(config);
        game::Player player(data, "scene-profile");
        player.document = {{"Characters", Json::array({data.character_defaults})}};
        player.begin();
        const auto before_ping = player.character();
        for (const auto counter : {"7", "-42", "invalid"}) {
            const auto acknowledgement = protocol::script(
                std::string("scNetPingAck ") + (std::string(counter) == "invalid" ? "0" : counter));
            player.output.clear();
            player.handle(Writer(0x10).zeros(28).cstring(std::string("csNetPing ") + counter).data);
            check((std::find(player.output.begin(), player.output.end(), acknowledgement) !=
                   player.output.end()) == bbo &&
                      player.character() == before_ping,
                  "Native BBO ping echoes a validated counter without changing progress or beta behavior");
        }
        player.output.clear();
        player.begin();
        if (bbo) {
            check(player.properties.at("ConsName") == "" && player.properties.at("ConsDept") == "" &&
                      player.properties.at("ConsFlag") == 0 && player.properties.at("ConsDuty") == 0,
                  "BBO initial HUD receives guild string properties before asynchronous social replies");
            const auto required = data.packets.properties(
                1, {{"ConsName", ""}, {"ConsFlag", 0}, {"ConsDuty", 0}, {"ConsDept", ""}}, true);
            const auto initial =
                std::find_if(player.output.begin(), player.output.end(), [](const Bytes &packet) {
                    return packet.size() >= 4 && packet[0] == 11 && packet[1] == 0;
                });
            check(initial != player.output.end() &&
                      std::search(initial->begin() + 4, initial->end(), required.begin() + 4,
                                  required.end()) != initial->end(),
                  "Required BBO guild strings are present in the initial own-property packet");
        }
        player.output.clear();
        player.enter_scene(1024002, game::Vec3{45.4f, 5.09f, -16.2f});
        const auto entry = Writer(3).u32(bbo ? 42 : 1).u32(bbo ? 1 : 0).u32(0).u32(1024002).data;
        check(std::find(player.output.begin(), player.output.end(), entry) != player.output.end(),
              "Scene entry uses BBO dynamic key/self ID while beta stays byte-identical");
    }
    check(client_variant(Json::object()) == ClientVariant::VcoBeta &&
              client_variant({{"ClientProtocol", "bbo"}}) == ClientVariant::BountyBay,
          "Original beta remains default; BBO is explicitly configured");
    bool rejected = false;
    try {
        (void)client_variant({{"ClientProtocol", "unknown"}});
    } catch (const std::invalid_argument &) {
        rejected = true;
    }
    check(rejected, "Unknown protocol cannot silently select an incompatible layout");

    const auto credentials = Writer(0)
                                 .raw(encode_identity("bbo_fixture"))
                                 .raw(encode_password(password_digest("fixture-password")))
                                 .zeros(20)
                                 .data;
    auto native = Writer(0x16).raw(std::span(credentials).subspan(2, 64)).zeros(323).data;
    native[66] = 't'; // Extended original-client metadata must not enter the digest.
    check(canonical_auth_packet(native, ClientVariant::BountyBay) == credentials &&
              canonical_auth_packet(credentials, ClientVariant::VcoBeta) == credentials,
          "BBO uses the same identity and password verification without changing beta packets");
    for (const auto &bad : {Writer(0x16).zeros(64).data, Writer(0x15).zeros(387).data, credentials}) {
        rejected = false;
        try {
            (void)canonical_auth_packet(bad, ClientVariant::BountyBay);
        } catch (const std::invalid_argument &) {
            rejected = true;
        }
        check(rejected, "Truncated and passwordless BBO logins are refused");
    }

    const auto creation = read_json("data/game/creation.json"),
               catalog = read_json("data/game/itemprops.json");
    Json characters = Json::array();
    for (const auto name : {"First", "Second", "Third", "Fourth", "Overflow"})
        characters.push_back({{"Name", name}, {"Role", 3001001}, {"Face", 3101001}, {"Body", 3401001}});
    const auto list = character_list(characters, catalog, creation, ClientVariant::BountyBay);
    check(list.size() == 0x2bb && list[10] == 4 && Reader(list).seek(11).u32() == 42,
          "BBO native header, four slots and dynamic key match the reference layout");
    for (std::size_t i = 0; i < 4; ++i) {
        const auto slot = 0x13b + i * 0x60;
        check(Reader(list).seek(slot).fixed(32) == characters[i]["Name"] &&
                  Reader(list).seek(slot + 0x34).u32() == 3001001 &&
                  Reader(list).seek(slot + 0x38).u32() == 3101001 &&
                  Reader(list).seek(slot + 0x3c).u32() == 3401001,
              "Each BBO slot preserves its name and original appearance without overlap");
        check(Reader(list).seek(slot + 0x30).u32() == 0,
              "Unproven character statistics are not synthesized from skill levels");
    }
    const auto beta = character_list(characters, catalog, creation);
    check(beta.size() == 199 && Reader(beta).seek(15).fixed(32) == "First" &&
              Reader(beta).seek(107).fixed(32) == "Second",
          "Original beta two-slot wire layout remains unchanged");

    RpcFixture rpc;
    TemporaryDatabase database;
    Json config = {{"ClientProtocol", "bbo"},
                   {"DatabasePath", database.path.string()},
                   {"Authentication", {{"Mode", "password"}}},
                   {"Endpoints",
                    {{"storage", Json::array({"127.0.0.1", rpc.port()})},
                     {"auth", Json::array({"127.0.0.1", rpc.port()})}}}};
    {
        storage::Repository registrar(database.path);
        login_fixture::seed(
            database.path, "login:bbo_fixture",
            login_fixture::document(Json::array({characters[0], characters[1], characters[2]})));
        registrar.register_credential("login:bbo_fixture",
                                      security::make_password_verifier(password_digest("fixture-password")));
    }
    auto store = services::storage(rpc.io, config), auth = services::auth(rpc.io, config);
    auto client = rpc.connect(config["Endpoints"]["auth"][1]);
    const auto request = [&](const std::string &session, const Bytes &packet) {
        return rpc.request(client, {{"op", "packet"}, {"session", session}, {"body", Json::binary(packet)}});
    };
    auto listed = request("create-fourth", native);
    check(bytes(listed.at("packets")[0])[10] == 3, "BBO authenticates existing three-character account");
    auto fourth = request("create-fourth", Writer(3).fixed("BboFourth", 32).zeros(7).data);
    const auto saved_list = bytes(fourth.at("packets")[0]);
    check(saved_list.size() == 0x2bb && saved_list[10] == 4 &&
              Reader(saved_list).seek(0x13b + 3 * 0x60).fixed(32) == "BboFourth",
          "BBO fourth character is committed through actual authenticated creation RPC");
    check(bytes(request("create-fourth", Writer(3).fixed("Fifth", 32).zeros(7).data).at("packets")[0]) ==
              Writer(0).u8(18).data,
          "BBO refuses a fifth character without replacing saved slots");
    rpc.request(client, {{"op", "close"}, {"session", "create-fourth"}});
    check(bytes(request("reconnect-fourth", native).at("packets")[0]) == saved_list,
          "BBO all four slots survive an authenticated reconnect");
    const auto entered = request("reconnect-fourth", Writer(2).zeros(48).u8(3).data);
    check(entered.at("enter").at("slot") == 3, "Fourth native BBO slot selects the persisted character");
    rpc.request(client, {{"op", "close"}, {"session", "reconnect-fourth"}});
    std::cout << "PASS explicit client profiles, BBO login normalization and four native slots\n";
}
