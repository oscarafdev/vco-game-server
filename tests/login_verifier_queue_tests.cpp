#include "login_fixture.hpp"
#include "rpc_fixture.hpp"
#include "vco/security/login_verifier.hpp"
void login_verifier_queue_tests() {
    using namespace vco;
    using login_fixture::check;
    RpcFixture f;
    const auto port = f.port();
    runtime::RpcServer storage(f.io, port);
    std::vector<runtime::Reply> waiting;
    storage.handler = [&](Json request, runtime::Reply reply, auto) {
        check(request.at("op") == "credential", "Authentication only requests credential records");
        waiting.push_back(std::move(reply));
    };
    auto connection = f.connect(port);
    Json config = {{"Authentication", {{"Mode", "development"}}}};
    security::LoginVerifier verifier(f.io, config, connection);
    int finished = 0;
    for (int i = 0; i < 32; ++i)
        verifier.verify("login:queued", Bytes(86), [&](Json result) {
            check(!result.value("ok", true), "Closing verifier refuses queued logins");
            ++finished;
        });
    std::optional<Json> overloaded;
    verifier.verify("login:overflow", Bytes(86), [&](Json result) { overloaded = result; });
    check(overloaded && overloaded->at("code") == 25, "Authentication admission queue has a fixed bound");
    f.wait_until([&] { return waiting.size() == 32; });
    bool drained = false;
    verifier.shutdown([&] { drained = true; });
    check(!drained, "Auth shutdown waits for outstanding credential operations");
    for (auto &reply : waiting)
        reply({{"ok", true}, {"found", false}, {"revision", 0}});
    f.wait_until([&] { return drained && finished == 32; });
    auto destroyed = std::make_unique<security::LoginVerifier>(f.io, config, connection);
    bool canceled = false;
    destroyed->verify("login:canceled", Bytes(86),
                      [&](Json result) { canceled = !result.value("ok", true); });
    f.wait_until([&] { return waiting.size() == 33; });
    destroyed.reset();
    waiting.back()({{"ok", true}, {"found", false}, {"revision", 0}});
    f.wait_until([&] { return canceled; });
    std::cout << "PASS bounded password admission, overload refusal, pending-login drain and safe late "
                 "callback cancellation\n";
}
