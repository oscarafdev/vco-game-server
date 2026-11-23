#include "login_fixture.hpp"
#include "vco/services/services.hpp"
void auth_service_tests() {
    using namespace login_fixture;
    using namespace vco::runtime;
    TemporaryDatabase fixture;
    auto qa = character("qatest", 1000), vco = character("Vco", 1024);
    {
        storage::Repository initial(fixture.path);
        seed(fixture.path, first.substr(0, 32), document(Json::array()));
        seed(fixture.path, second.substr(0, 32), document(Json::array({qa})));
        seed(fixture.path, control.substr(0, 32), document(Json::array({vco})));
        seed(fixture.path, "blocked-old",
             document(Json::array({character("One", 1), character("Two", 2), character("Three", 3)})));
    }
    asio::io_context io;
    auto free_port = [&]() {
        Tcp::acceptor socket(io, {Tcp::v4(), 0});
        return socket.local_endpoint().port();
    };
    auto storage_port = free_port(), auth_port = free_port();
    while (auth_port == storage_port)
        auth_port = free_port();
    Json config = {{"DatabasePath", fixture.path.string()},
                   {"Authentication", {{"Mode", "development"}}},
                   {"Endpoints",
                    {{"storage", Json::array({"127.0.0.1", storage_port})},
                     {"auth", Json::array({"127.0.0.1", auth_port})}}},
                   {"LegacyAccountAliases", {{control.substr(0, 32), "vcotest"}, {"blocked-old", "denied"}}}};
    auto storage_service = services::storage(io, config), auth_service = services::auth(io, config);
    auto client = std::make_shared<RpcClient>(io);
    bool connected = false;
    client->availability = [&](bool up) { connected = up; };
    client->connect("127.0.0.1", auth_port);
    auto until = [&](const std::function<bool()> &done) {
        auto end = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        while (!done() && std::chrono::steady_clock::now() < end) {
            io.restart();
            io.run_for(std::chrono::milliseconds(10));
        }
        check(done(), "Real authentication RPC completed before deadline");
    };
    until([&] { return connected; });
    auto call = [&](Json request) {
        bool done = false;
        Json response;
        client->request(std::move(request), [&](Json result) {
            response = std::move(result);
            done = true;
        });
        until([&] { return done; });
        return response;
    };
    auto login = [&](const std::string &session, const Bytes &body) {
        return call({{"op", "packet"}, {"session", session}, {"body", Json::binary(body)}});
    };
    auto expected = protocol::character_list(Json::array({qa, vco}), read_json("data/game/itemprops.json"), read_json("data/game/creation.json"));
    auto result = login("first-session", packet(first));
    check(result.at("ok") && bytes(result.at("packets")[0]) == expected,
          "Actual Auth RPC returns both migrated original characters using configured alias");
    auto foreign = std::make_shared<RpcClient>(io);
    foreign->connect("127.0.0.1", auth_port);
    bool refused = false;
    foreign->request({{"op", "close"}, {"session", "first-session"}},
                     [&](Json reply) { refused = !reply.value("ok", false); });
    until([&] { return refused; });
    foreign.reset();
    check(bytes(login("first-session", packet(first)).at("packets")[0]) == expected,
          "Foreign gateway transport cannot close or steal a live login session");
    check(bytes(login("duplicate-session", packet(second)).at("packets")[0]) ==
              protocol::Writer(0).u8(8).data,
          "Canonical lease refuses a concurrent duplicate login");
    call({{"op", "close"}, {"session", "first-session"}});
    result = login("second-session", packet(second));
    check(bytes(result.at("packets")[0]) == expected,
          "Different captured beta padding reconnects to identical character slots");
    call({{"op", "close"}, {"session", "second-session"}});
    auto orphan = std::make_shared<RpcClient>(io);
    orphan->connect("127.0.0.1", auth_port);
    bool authenticated = false, selected = false;
    orphan->request({{"op", "packet"}, {"session", "orphan-login"}, {"body", Json::binary(packet(first))}},
                    [&](Json result) { authenticated = bytes(result.at("packets")[0]) == expected; });
    until([&] { return authenticated; });
    orphan->request({{"op", "packet"},
                     {"session", "orphan-login"},
                     {"body", Json::binary(protocol::Writer(2).zeros(48).u8(0).data)}},
                    [&](Json result) { selected = result.contains("enter"); });
    until([&] { return selected; });
    orphan.reset();
    bool reclaimed = false;
    for (int i = 0; i < 25 && !reclaimed; ++i) {
        result = login("after-orphan", packet(first));
        reclaimed = bytes(result.at("packets")[0]) == expected;
        if (!reclaimed) {
            io.restart();
            io.run_for(std::chrono::milliseconds(10));
        }
    }
    check(reclaimed, "Abrupt gateway loss releases even an Auth token selected but never handed to a zone");
    call({{"op", "close"}, {"session", "after-orphan"}});
    auto denied = protocol::Writer(0).raw(protocol::encode_identity("denied")).zeros(52).data;
    check(bytes(login("refused-session", denied).at("packets")[0]) == protocol::Writer(0).u8(18).data,
          "Unsafe legacy merge returns native login refusal without hiding old characters");
    check(bytes(login("invalid-session", packet(control)).at("packets")[0]) == protocol::Writer(0).u8(1).data,
          "An alias of an old stored key does not authorize a malformed incoming identity");
    bool stopped = false;
    auth_service->shutdown([&] { stopped = true; });
    until([&] { return stopped; });
    stopped = false;
    storage_service->shutdown([&] { stopped = true; });
    until([&] { return stopped; });
    client.reset();
    auth_service.reset();
    storage_service.reset();
    storage::Repository reopened(fixture.path);
    check(reopened.apply({{"op", "load"}, {"account", "login:vcotest"}}).at("document").at("Characters") ==
              Json::array({qa, vco}),
          "Authentication migration persisted original balances across service shutdown");
    check(
        reopened.apply({{"op", "load"}, {"account", "blocked-old"}}).at("document").at("Characters").size() ==
            3,
        "Refused authentication retains every legacy slot");
    claim(reopened, "login:denied", "next-session");
    std::cout << "PASS real Auth/Storage TCP login, configured legacy aliases, duplicate login refusal, "
                 "reconnect, safe native error and durable preservation\n";
}
