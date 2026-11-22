#include "actor_storage_fixture.hpp"
#include "vco/game/money_transfer.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void money_transfer_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto a = std::make_shared<Player>(data, "money-A"), b = std::make_shared<Player>(data, "money-B");
    int object = 5000;
    for (auto &p : std::vector{a, b}) {
        auto record = data.character_defaults;
        record["Name"] = p->session;
        record["Scene"] = p == a ? 1024002 : 1032002;
        record["Money"] = 1000;
        p->account = p->session;
        p->object = ++object;
        p->document = {{"Characters", Json::array({record})}};
        p->begin();
        data.world->join(p);
    }
    ActorStorageFixture fixture;
    fixture.attach(a);
    fixture.attach(b);
    a->command({"SendMoney", "money-B", "200"});
    check(a->transaction_pending && b->transaction_pending && a->character()["Money"] == 1000,
          "Source money command reserves both accounts without early debit or invented scene/range limits");
    b->busy = true;
    fixture.tick();
    check(fixture.acknowledgements.empty(), "Money transfer waits for recipient save");
    b->busy = false;
    fixture.tick();
    check(a->character()["Money"] == 800 && b->character()["Money"] == 1200 && fixture.published == 0,
          "Debit and credit are prepared together before any success publication");
    fixture.acknowledge();
    fixture.reopen();
    check(fixture.load(a->account)["document"]["Characters"][0]["Money"] == 800 &&
              fixture.load(b->account)["document"]["Characters"][0]["Money"] == 1200,
          "Both wallets survive SQLite restart");
    a->command({"SendMoney", "20", "money-B"});
    fixture.tick();
    fixture.acknowledge();
    check(a->character()["Money"] == 780 && b->character()["Money"] == 1220,
          "Original amount-first command form remains supported");
    auto cap = data.rules["Economy"]["SilverCap"].get<int>();
    b->character()["Money"] = cap - 1;
    transfer_money(*a, "money-B", 2);
    fixture.tick();
    check(fixture.acknowledgements.empty() && a->character()["Money"] == 780 &&
              b->character()["Money"] == cap - 1,
          "Recipient silver cap refuses whole transfer instead of destroying overflowing money");
    transfer_money(*a, "money-A", 1);
    transfer_money(*a, "missing", 1);
    transfer_money(*a, "money-B", 0);
    transfer_money(*a, "money-B", 781);
    check(!a->transaction_pending, "Self, offline, zero and unaffordable transfers cannot mutate wallets");
    transfer_money(*a, "money-B", 1);
    b->leaving = true;
    fixture.tick();
    check(a->character()["Money"] == 780 && b->character()["Money"] == cap - 1 && !a->transaction_pending,
          "Recipient departure before preparation cancels debit");
    std::cout << "PASS original SendMoney forms, cross-scene wallets, busy ordering, durable atomic transfer "
                 "and silver-cap conservation\n";
}
