#include "persistence_fixture.hpp"
#include "vco/protocol/packets.hpp"
#include "vco/services/services.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void social_service_tests() {
    using namespace vco;
    using namespace vco::runtime;
    using namespace vco::protocol;
    asio::io_context io;
    Tcp::acceptor reservation(io, Tcp::endpoint(Tcp::v4(), 0));
    auto port = reservation.local_endpoint().port();
    reservation.close();
    TemporaryDatabase database;
    Tcp::acceptor storage_reservation(io, Tcp::endpoint(Tcp::v4(), 0));
    auto storage_port = storage_reservation.local_endpoint().port();
    storage_reservation.close();
    Json config = {{"DatabasePath", database.path.string()},
                   {"Endpoints",
                    {{"social", Json::array({"127.0.0.1", port})},
                     {"storage", Json::array({"127.0.0.1", storage_port})}}}};
    auto storage_service = services::storage(io, config);
    auto service = services::social(io, config);
    auto first = std::make_shared<RpcClient>(io), second = std::make_shared<RpcClient>(io);
    first->connect("127.0.0.1", port);
    second->connect("127.0.0.1", port);
    Packets protocol("data");
    std::vector<Bytes> a_packets, b_packets;
    Json a_properties = Json::object(), b_properties = Json::object();
    bool joined = false, expect_disconnect = false, done = false, offline = false;
    auto profile = [](const std::string &name, int object, int scene) {
        return Json{{"Name", name},
                    {"Title", ""},
                    {"ChatTitle", "Lv4"},
                    {"Photo", 3101001},
                    {"Skills", 4},
                    {"Country", "-"},
                    {"Scene", scene},
                    {"Object", object},
                    {"Friends", Json::array()},
                    {"Blacklist", Json::array()},
                    {"EnableTeam", 1}};
    };
    auto a = profile("Alice", 1001, 1024002);
    a["Friends"].push_back("Bob");
    auto b = profile("Bob", 1002, 1032002);
    auto offline_packet = protocol.table_rows("Friends", Json::array({{"Bob", 2}}));
    first->notification = [&](Json event) {
        auto &update = event["social"];
        if (update.contains("properties"))
            a_properties.update(update["properties"]);
        if (update.contains("packets"))
            for (auto &packet : update["packets"]) {
                auto decoded = bytes(packet);
                a_packets.push_back(decoded);
                if (expect_disconnect && !offline && decoded == offline_packet) {
                    offline = true;
                    first->request({{"op", "command"},
                                    {"session", "a"},
                                    {"words", Json::array({"GetPlayerInfo", "Bob"})}},
                                   [&](Json result) {
                                       check(
                                           result.value("ok", false),
                                           "Remaining social owner can issue commands after peer disconnect");
                                       done = true;
                                       io.stop();
                                   });
                }
            }
    };
    second->notification = [&](Json event) {
        auto &update = event["social"];
        if (update.contains("properties"))
            b_properties.update(update["properties"]);
        if (update.contains("packets"))
            for (auto &packet : update["packets"])
                b_packets.push_back(bytes(packet));
    };
    asio::steady_timer deadline(io);
    deadline.expires_after(std::chrono::seconds(5));
    deadline.async_wait([&](std::error_code error) {
        if (!error)
            io.stop();
    });
    first->request({{"op", "join"}, {"session", "a"}, {"profile", a}}, [&](Json result) {
        check(result.value("ok", false), "First zone registers social member");
        second->request({{"op", "join"}, {"session", "b"}, {"profile", b}}, [&](Json result) {
            check(result.value("ok", false), "Second independent zone registers social member");
            second->request(
                {{"op", "command"}, {"session", "a"}, {"words", Json::array({"FallOut"})}}, [&](Json result) {
                    check(!result.value("ok", true), "Another zone peer cannot impersonate session owner");
                    first->request(
                        {{"op", "command"}, {"session", "a"}, {"words", Json::array({"TeamInvite", "Bob"})}},
                        [&](Json result) {
                            check(result.value("ok", false), "Team invite routes from first zone");
                            second->request(
                                {{"op", "command"}, {"session", "b"}, {"words", Json::array({"Team", "1"})}},
                                [&](Json result) {
                                    check(result.value("ok", false),
                                          "Team acceptance routes from second zone");
                                    first->request(
                                        {{"op", "command"},
                                         {"session", "a"},
                                         {"words", Json::array({"GetPlayerInfo", "Bob"})}},
                                        [&](Json result) {
                                            check(result.value("ok", false),
                                                  "Profile lookup forms an ordered cross-zone delivery "
                                                  "barrier");
                                            check(a_properties.value("TeamNum", 0) > 0 &&
                                                      a_properties["TeamNum"] == b_properties["TeamNum"],
                                                  "Both independent zone peers receive same team identity");
                                            joined = true;
                                            expect_disconnect = true;
                                            second.reset();
                                        });
                                });
                        });
                });
        });
    });
    io.run();
    auto has = [](const auto &packets, const Bytes &expected) {
        return std::find(packets.begin(), packets.end(), expected) != packets.end();
    };
    check(done && joined && offline && a_properties["TeamNum"] == 0,
          "Destroyed zone RPC client releases transport, removes presence and disbands its two-member team");
    check(has(a_packets, protocol.table_rows("Friends", Json::array({{"Bob", 3}}))) &&
              has(b_packets, question_box("Alice invites you to join a team.", "Team 1", "Team 0")),
          "Original friend presence and invitation packets cross real TCP connections");
    check(has(a_packets, player_info("Bob", 0, "-", "-", "-")),
          "Disconnected member is absent from original player-info lookup");
    first.reset();
    service.reset();
    std::cout << "PASS real social TCP routing between zone peers, ownership checks, original team/friend "
                 "packets and transport-disconnect cleanup\n";
}
