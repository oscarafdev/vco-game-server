#include "persistence_fixture.hpp"
#include "vco/services/services.hpp"
void storage_service_tests() {
    using namespace vco;
    using namespace vco::runtime;
    TemporaryDatabase fixture;
    asio::io_context io;
    Tcp::acceptor reservation(io, Tcp::endpoint(Tcp::v4(), 0));
    auto port = reservation.local_endpoint().port();
    reservation.close();
    Json config = {{"DatabasePath", fixture.path.string()},
                   {"Endpoints", {{"storage", Json::array({"127.0.0.1", port})}}}};
    auto service = services::storage(io, config);
    auto client = std::make_shared<RpcClient>(io);
    client->connect("127.0.0.1", port);
    constexpr int count = 96;
    int replies = 0;
    bool durable = true, drained = false;
    asio::steady_timer deadline(io);
    deadline.expires_after(std::chrono::seconds(5));
    deadline.async_wait([&](std::error_code error) {
        if (!error)
            io.stop();
    });
    for (int i = 0; i < count; ++i) {
        std::string account = "batch-" + std::to_string(i);
        client->request(
            {{"op", "claim"}, {"account", account}, {"owner", account}}, [&, account](Json claimed) {
                if (!claimed.value("ok", false)) {
                    durable = false;
                    io.stop();
                    return;
                }
                Json document = {{"Characters", Json::array({Json{{"Name", account}, {"Money", 123}}})}};
                client->request({{"op", "commit"},
                                 {"account", account},
                                 {"owner", account},
                                 {"revision", 0},
                                 {"document", document},
                                 {"commandId", account}},
                                [&, account, document](Json committed) {
                                    if (!committed.value("ok", false) || committed["revision"] != 1)
                                        durable = false;
                                    storage::Repository observer(fixture.path);
                                    auto read = observer.apply({{"op", "load"}, {"account", account}});
                                    if (read["revision"] != 1 || read["document"] != document)
                                        durable = false;
                                    if (++replies == count)
                                        service->shutdown([&] {
                                            drained = true;
                                            io.stop();
                                        });
                                });
            });
    }
    io.run();
    service.reset();
    if (!durable || !drained || replies != count)
        throw std::runtime_error(
            "Storage RPC must acknowledge all batched saves only after durable commit and drain on shutdown");
    std::cout << "PASS 96 queued storage RPC saves observed durable before acknowledgement and drained on "
                 "shutdown\n";
}
