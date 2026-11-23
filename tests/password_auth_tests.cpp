#include "login_fixture.hpp"
#include "rpc_fixture.hpp"
#include "vco/protocol/password.hpp"
#include "vco/security/login_verifier.hpp"
#include "vco/security/password_verifier.hpp"
#include "vco/services/services.hpp"
void password_auth_tests() {
    using namespace login_fixture;
    using namespace vco::protocol;
    RpcFixture f;
    TemporaryDatabase fixture;
    const auto storage_port = f.port(), auth_port = f.port();
    Json config = {{"DatabasePath", fixture.path.string()},
                   {"Authentication", {{"Mode", "password"}}},
                   {"Endpoints",
                    {{"storage", Json::array({"127.0.0.1", storage_port})},
                     {"auth", Json::array({"127.0.0.1", auth_port})}}}};
    auto record = character("Existing", 4321);
    {
        storage::Repository registrar(fixture.path);
        seed(fixture.path, "login:authqa", document(Json::array({record})));
        registrar.register_credential("login:authqa",
                                      security::make_password_verifier(password_digest("Correct-111")));
    }
    auto store = services::storage(f.io, config), auth = services::auth(f.io, config);
    auto client = f.connect(auth_port), db = f.connect(storage_port);
    const auto login_packet = [](const std::string &account, const std::string &password) {
        return Writer(0)
            .raw(encode_identity(account))
            .raw(encode_password(password_digest(password)))
            .zeros(20)
            .data;
    };
    const auto login = [&](const std::string &sid, const Bytes &packet) {
        auto result = f.request(client, {{"op", "packet"}, {"session", sid}, {"body", Json::binary(packet)}});
        return bytes(result.at("packets")[0]);
    };
    const auto denied = Writer(0).u8(1).data;
    check(login("wrong", login_packet("authqa", "wrong")) == denied,
          "Wrong password never exposes character selection");
    check(login("wrong", login_packet("not-registered", "Correct-111")) == denied,
          "Unknown accounts receive the same native refusal and are never automatically enrolled");
    check(!f.request(db, {{"op", "export"}})["accounts"].contains("login:not-registered"),
          "Refused authentication creates no account or progress document");
    auto expected = character_list(Json::array({record}), read_json("data/game/itemprops.json"), read_json("data/game/creation.json"));
    check(login("same-session", login_packet("authqa", "wrong")) == denied &&
              login("same-session", login_packet("AUTHQA", "Correct-111")) == expected,
          "Retry with correct password works on the same connection, preserving native character data");
    check(login("duplicate", login_packet("authqa", "Correct-111")) == Writer(0).u8(8).data,
          "Password verification preserves duplicate-session exclusion");
    f.request(client, {{"op", "close"}, {"session", "same-session"}});
    check(login("reconnect", login_packet("authqa", "Correct-111")) == expected,
          "Correct-password reconnect retains existing characters and balances");
    f.request(client, {{"op", "close"}, {"session", "reconnect"}});
    // Development mode only bypasses unprovisioned accounts, never an enrolled password.
    auto development_config = config;
    development_config["Authentication"]["Mode"] = "development";
    security::LoginVerifier development(f.io, development_config, db);
    std::optional<Json> result;
    development.verify("login:authqa", login_packet("authqa", "wrong"), [&](Json value) { result = value; });
    f.wait_until([&] { return result.has_value(); });
    check(!result->at("ok").get<bool>(), "Development mode cannot bypass registered credentials");
    bool drained = false;
    development.shutdown([&] { drained = true; });
    f.wait_until([&] { return drained; });
    std::cout << "PASS password Auth RPC: wrong/unknown refusal, no auto-enrollment, same-session retry, "
                 "canonical identity, exclusive session, reconnect and no development bypass\n";
}
