#include "vco/game/items.hpp"
#include "zone_cluster_fixture.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void cross_zone_accounts_tests() {
    using namespace vco;
    using namespace vco::protocol;
    if (!std::getenv("VCO_RESOURCE_PATH"))
        return;
    ZoneClusterFixture f;
    auto record = [&](const std::string &name, int scene, int money) {
        auto c = f.zone(false)->data.character_defaults;
        c["Name"] = name;
        c["Money"] = money;
        c["Scene"] = scene;
        c["Prologue"] = {{"Step", "Completed"}};
        c["Position"] =
            scene == 1024002 ? Json::array({45.4f, 5.09f, -16.2f}) : Json::array({86.85f, 4.15f, 95.28f});
        f.zone(false)->data.initialize(c);
        return c;
    };
    auto seed = [&](const std::string &account, const std::string &sid, Json characters) {
        check(f.request(f.db, {{"op", "claim"}, {"account", account}, {"owner", sid}})["ok"],
              "Private cross-zone account claimed");
        check(f.request(f.db, {{"op", "commit"},
                               {"account", account},
                               {"owner", sid},
                               {"revision", 0},
                               {"commandId", sid + "-seed"},
                               {"document",
                                {{"Characters", std::move(characters)},
                                 {"UnknownAccountField", "preserved"}}}})["ok"],
              "Private cross-zone characters durable");
    };
    const std::string sender_account = "login:cross-sender", receiver_account = "login:cross-receiver",
                      a = "sender-sid", b = "receiver-sid";
    seed(sender_account, a, Json::array({record("RemoteSender", 1024002, 1000)}));
    auto alternative = record("RemoteAlt", 1024002, 500);
    alternative["FutureField"] = "preserved";
    seed(receiver_account, b, Json::array({record("RemoteReceiver", 1032002, 1000), alternative}));
    auto sender_gateway = f.connect(f.west_port), receiver_gateway = f.connect(f.east_port);
    std::vector<Bytes> receiver_packets;
    receiver_gateway->notification = [&](Json event) {
        for (auto &packet : event.value("packets", Json::array()))
            receiver_packets.push_back(bytes(packet));
    };
    check(f.request(sender_gateway, {{"op", "join"},
                                     {"session", a},
                                     {"enter", {{"account", sender_account}, {"slot", 0}}}})["ok"] &&
              f.request(receiver_gateway, {{"op", "join"},
                                           {"session", b},
                                           {"enter", {{"account", receiver_account}, {"slot", 0}}}})["ok"],
          "Two accounts enter different real zones");
    auto sender = f.zone(false)->actors.at(a).player, receiver = f.zone(true)->actors.at(b).player;
    auto command = [&](const auto &gateway, const std::string &sid, const std::string &text) {
        check(f.request(gateway, {{"op", "packet"},
                                  {"session", sid},
                                  {"body", Json::binary(Writer(0x0b).cstring(text).data)}})["ok"],
              "Original game command accepted by owning zone");
    };
    auto idle = [&] {
        return !sender->busy && !receiver->busy && !sender->transaction_pending &&
               !receiver->transaction_pending && f.zone(false)->directory->idle() &&
               f.zone(true)->directory->idle();
    };
    command(sender_gateway, a, "SendMoney RemoteReceiver 200");
    f.wait_until([&] {
        return sender->character()["Money"] == 800 && receiver->character()["Money"] == 1200 && idle();
    });
    f.wait_until([&] {
        return std::find(receiver_packets.begin(), receiver_packets.end(),
                         system_message("RemoteSender sent you 200 gold.")) != receiver_packets.end();
    });
    check(receiver->properties["Money"] == 1200,
          "Recipient interface is refreshed only after durable reservation recovery");
    check(f.request(f.db, {{"op", "load"},
                           {"account", sender_account}})["document"]["Characters"][0]["Money"] == 800 &&
              f.request(f.db, {{"op", "load"},
                               {"account", receiver_account}})["document"]["Characters"][0]["Money"] == 1200,
          "Cross-zone debit/credit are persisted atomically");
    command(sender_gateway, a, "SendMoney RemoteAlt 1");
    f.wait_until([&] { return sender->commands.empty() && idle(); });
    check(sender->character()["Money"] == 800 && receiver->document["Characters"][1]["Money"] == 500,
          "An offline alternate stays ineligible for original online-only money transfer");
    auto cap = sender->data.rules["Economy"]["SilverCap"].get<int>();
    command(receiver_gateway, b, "/money " + std::to_string(cap - 1));
    f.wait_until([&] { return receiver->character()["Money"] == cap - 1 && idle(); });
    command(sender_gateway, a, "SendMoney RemoteReceiver 2");
    f.wait_until([&] { return sender->commands.empty() && idle(); });
    check(sender->character()["Money"] == 800 && receiver->character()["Money"] == cap - 1,
          "Original silver cap refuses whole cross-zone transfer without destroying coins");
    command(receiver_gateway, b, "/money 1200");
    f.wait_until([&] { return receiver->character()["Money"] == 1200 && idle(); });
    command(sender_gateway, a, "SendMoney RemoteReceiver 10");
    command(receiver_gateway, b, "SendMoney RemoteSender 7");
    f.wait_until([&] { return sender->commands.empty() && receiver->commands.empty() && idle(); });
    check(sender->fault.empty() && receiver->fault.empty() && !sender->leaving && !receiver->leaving &&
              sender->character()["Money"].get<int>() + receiver->character()["Money"].get<int>() == 2000,
          "Simultaneous opposite transfers complete or refuse contention without cyclic reservation waits, "
          "double debits or disconnects");
    command(sender_gateway, a, "/money 800");
    command(receiver_gateway, b, "/money 1200");
    f.wait_until([&] {
        return sender->character()["Money"] == 800 && receiver->character()["Money"] == 1200 && idle();
    });
    sender->character()["Items"]["9"] = sender->product(sender->data.mail_rules["Paper"]["Name"], 3);
    sender->character()["Bags"]["1"]["1"]["WearLoss"] = 9;
    auto equipment = sender->character()["Bags"]["1"]["1"];
    sender->dirty = true;
    f.wait_until([&] { return !sender->dirty && idle(); });
    command(sender_gateway, a, "SendSM 3 9 RemoteReceiver;RemoteAlt Original mail across zones");
    f.wait_until([&] {
        return receiver->character()["Letters"].size() == 1 &&
               receiver->document["Characters"][1]["Letters"].size() == 1 && idle();
    });
    check(sender->character()["Items"]["9"]["Amount"] == 2 &&
              receiver->document["Characters"][1]["Position"] == alternative["Position"] &&
              receiver->document["Characters"][1]["FutureField"] == "preserved",
          "One paper delivers to both slots of a remote account without moving or overwriting alternate "
          "character fields");
    command(sender_gateway, a, "SendItem 1 1 1 RemoteReceiver Preserved equipment");
    f.wait_until([&] { return receiver->character()["Parcels"].size() == 1 && idle(); });
    check(!sender->character()["Bags"]["1"].contains("1") &&
              receiver->character()["Parcels"][0]["Item"] == equipment,
          "Cross-zone parcel moves exact physical GUID, wear and attributes once");
    command(receiver_gateway, b, "GetRecvItem 1 2");
    f.wait_until([&] { return receiver->character()["Parcels"].empty() && idle(); });
    bool stored = false;
    for (auto &item : receiver->character()["Warehouse"])
        if (item == equipment)
            stored = true;
    check(stored, "Remote recipient can use original parcel-to-warehouse action after resuming");
    auto coordinator = f.connect(f.east_port), foreign = f.connect(f.east_port);
    auto reserved =
        f.request(coordinator, {{"op", "reserve-account"}, {"session", ""}, {"account", receiver_account}});
    check(reserved.value("ok", false) && receiver->busy,
          "Reservation pauses the original actor without changing its transport session");
    check(!f.request(foreign, {{"op", "finish-account"},
                               {"session", ""},
                               {"account", receiver_account},
                               {"owner", reserved["owner"]}})["ok"]
               .get<bool>(),
          "A different internal peer cannot finish or fence another coordinator's reservation");
    auto edited = reserved["document"];
    edited["Characters"][0]["Money"] = 1209;
    check(f.request(f.db, {{"op", "commit"},
                           {"account", receiver_account},
                           {"owner", reserved["owner"]},
                           {"revision", reserved["revision"]},
                           {"document", edited},
                           {"commandId", "disconnect-after-commit"}})["ok"],
          "Simulated coordinator commits before losing its acknowledgement transport");
    command(receiver_gateway, b, "/money 1210");
    coordinator.reset();
    f.wait_until([&] { return receiver->character()["Money"] == 1210 && idle(); });
    check(
        !f.request(f.db, {{"op", "renew"}, {"account", receiver_account}, {"owner", reserved["owner"]}})["ok"]
                .get<bool>() &&
            receiver->session == b,
        "Disconnect recovery fences old token before replaying queued owner commands");
    coordinator = f.connect(f.east_port);
    reserved =
        f.request(coordinator, {{"op", "reserve-account"}, {"session", ""}, {"account", receiver_account}});
    check(reserved.value("ok", false), "Another reservation can follow a recovered transport loss");
    f.zone(true)->actors.at(b).account_host->tick(game::Clock::now() + std::chrono::seconds(31));
    f.wait_until(idle);
    check(
        !f.request(f.db, {{"op", "renew"}, {"account", receiver_account}, {"owner", reserved["owner"]}})["ok"]
             .get<bool>(),
        "Expired coordinator is fenced while original actor resumes");
    reserved =
        f.request(coordinator, {{"op", "reserve-account"}, {"session", ""}, {"account", receiver_account}});
    check(reserved["ok"], "Drain fixture reservation starts");
    f.stop_zones();
    auto final = f.request(f.db, {{"op", "load"}, {"account", receiver_account}})["document"];
    check(final["Characters"][0]["Money"] == 1210 && final["Characters"][1]["Money"] == 500 &&
              final["Characters"][1]["Letters"].size() == 1 && final["UnknownAccountField"] == "preserved",
          "Shutdown recalls delegated writer, checkpoints both character slots and retains unrelated account "
          "fields");
    check(f.request(f.db, {{"op", "claim"}, {"account", receiver_account}, {"owner", "after-drain"}})["ok"],
          "Draining releases only the recovered host token");
    coordinator.reset();
    foreign.reset();
    sender_gateway.reset();
    receiver_gateway.reset();
    std::cout << "PASS cross-zone real TCP accounts: atomic online money, silver cap, offline alternate, "
                 "multi-slot letters, physical parcel/warehouse, live projection, foreign-peer fencing, "
                 "disconnect/expiry recovery and drain\n";
}
