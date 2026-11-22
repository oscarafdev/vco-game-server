#include "actor_storage_fixture.hpp"
#include "vco/game/account_directory.hpp"
#include "vco/game/items.hpp"
#include "vco/game/world.hpp"
namespace {
void check(bool ok, const char *why) {
    if (!ok)
        throw std::runtime_error(why);
}
} // namespace
void mail_tests() {
    using namespace vco;
    using namespace vco::game;
    auto config = read_json("config/server.json");
    if (auto path = std::getenv("VCO_RESOURCE_PATH"))
        config["ResourcePath"] = path;
    Data data(config);
    auto sender = std::make_shared<Player>(data, "mail-sender"),
         receiver = std::make_shared<Player>(data, "mail-receiver");
    int object = 2000;
    for (auto &p : std::vector{sender, receiver}) {
        auto record = data.character_defaults;
        record["Name"] = p == sender ? "MailSender" : "MailOnline";
        record["Scene"] = 1024002;
        record["Money"] = 1000;
        record["Position"] = {0, 0, 0};
        p->account = p->session;
        p->object = ++object;
        p->document = {{"Characters", Json::array({record})}};
        p->begin();
        data.world->join(p);
    }
    auto paper = sender->product(data.mail_rules["Paper"]["Name"], 3);
    sender->character()["Items"]["9"] = paper;
    auto projected = data.item_properties(paper, 9);
    check(projected["Kind"] == 23 && projected["PaperType"] == 0 && projected["MaxLen"] == 70,
          "Original letter paper enables native letter controls");
    auto &sword = sender->character()["Bags"]["1"]["1"];
    sword["WearLoss"] = 9;
    auto identity = sword["InstanceId"];
    ActorStorageFixture fixture;
    fixture.attach(sender);
    fixture.attach(receiver);
    auto offline = receiver->character();
    offline["Name"] = "MailOffline";
    offline["Position"] = {64, 4, 11};
    offline["Money"] = 765;
    offline["Unrecognized"] = "keep";
    fixture.repository->apply({{"op", "claim"}, {"account", "mail-offline"}, {"owner", "seed"}});
    fixture.repository->apply({{"op", "commit"},
                               {"account", "mail-offline"},
                               {"owner", "seed"},
                               {"revision", 0},
                               {"document", {{"Characters", Json::array({offline})}}},
                               {"commandId", "mail-seed"}});
    fixture.repository->apply({{"op", "release"}, {"account", "mail-offline"}, {"owner", "seed"}});
    auto directory = std::make_shared<AccountDirectory>(data, [&](Json command, auto complete) {
        try {
            complete(fixture.repository->apply(command));
        } catch (const std::exception &error) {
            complete(Json{{"ok", false}, {"error", error.what()}});
        }
    });
    sender->resolve_characters = [directory](auto names, auto complete) {
        directory->resolve(std::move(names), std::move(complete));
    };
    sender->send_letter(3, 1, "MailOnline", "No paper");
    check(!sender->transaction_pending, "Non-paper item cannot send mail");
    receiver->output.clear();
    sender->send_letter(3, 9, "MailOnline;MailOffline;mailonline", std::string(75, 'x'));
    check(sender->transaction_pending && sender->character()["Items"]["9"]["Amount"] == 3,
          "Letter waits for atomic ownership without consuming paper early");
    fixture.tick();
    check(receiver->output.empty() && receiver->character()["Letters"].size() == 1 &&
              sender->character()["Items"]["9"]["Amount"] == 2,
          "Multi-recipient delivery consumes exactly one paper but remains silent before durable "
          "acknowledgement");
    fixture.acknowledge();
    check(!receiver->output.empty() &&
              receiver->character()["Letters"][0]["Content"].get<std::string>().size() == 70,
          "Durable online recipient receives shortened original-size letter notification");
    auto saved = fixture.load("mail-offline");
    auto &mailed = saved["document"]["Characters"][0];
    check(mailed["Letters"].size() == 1 && mailed["NextLetterId"] == 2 &&
              mailed["Position"] == Json::array({64, 4, 11}) && mailed["Unrecognized"] == "keep" &&
              mailed["Money"] == 765,
          "Offline mail is durable without moving character or charging invented postage");
    check(fixture.repository
              ->apply({{"op", "claim"}, {"account", "mail-offline"}, {"owner", "mail-login-check"}})["ok"]
              .get<bool>(),
          "Offline account can log in after committed delivery");
    fixture.repository->apply(
        {{"op", "release"}, {"account", "mail-offline"}, {"owner", "mail-login-check"}});
    receiver->receive_mail();
    check(receiver->character()["Letters"][0]["Delivered"] == true,
          "Receive command marks pending letter delivered");
    receiver->keep_letter(1);
    check(receiver->character()["Letters"][0]["Saved"] == true, "Original SaveSM preserves letter");
    receiver->discard_letter(1);
    check(receiver->character()["Letters"].empty(), "Original RemoveSM removes only requested letter");
    receiver->character()["Blacklist"].push_back("MailSender");
    sender->send_letter(3, 9, "MailOffline;MailOnline", "Rejected for everyone");
    fixture.tick();
    check(fixture.acknowledgements.empty() && sender->character()["Items"]["9"]["Amount"] == 2 &&
              fixture.load("mail-offline")["document"]["Characters"][0]["Letters"].size() == 1,
          "One blocked recipient rejects whole letter without partial delivery or paper loss");
    receiver->character()["Blacklist"] = Json::array();
    sender->send_parcel(1, 1, 1, "MailOffline", std::string(50, 'p'));
    fixture.tick();
    check(!sender->character()["Bags"]["1"].contains("1"), "Prepared parcel withdraws exact equipment piece");
    fixture.acknowledge();
    fixture.reopen();
    saved = fixture.load("mail-offline");
    auto parcel = saved["document"]["Characters"][0]["Parcels"][0];
    check(
        parcel["Item"]["InstanceId"] == identity && parcel["Item"]["WearLoss"] == 9 &&
            parcel["Message"].get<std::string>().size() == 40 && parcel["View"] == 1,
        "Offline parcel retains physical equipment, original tab and clipped message across SQLite restart");
    auto reconnect = std::make_shared<Player>(data, "mail-offline-reconnect");
    reconnect->account = "mail-offline";
    reconnect->object = 2003;
    reconnect->document = saved["document"];
    reconnect->revision = saved["revision"];
    reconnect->begin();
    data.world->join(reconnect);
    check(reconnect->character()["Parcels"].size() == 1 && reconnect->motion.now().x == 64,
          "Offline recipient reconnects at original position with waiting parcel");
    reconnect->take_parcel(1, 3);
    check(reconnect->character()["Parcels"].size() == 1,
          "Original cabin destination explicitly refuses without deleting parcel");
    reconnect->take_parcel(1, 1);
    check(reconnect->character()["Parcels"].empty(), "Parcel can be taken into source bag tab");
    auto &bag = reconnect->character()["Bags"]["1"];
    auto found =
        std::find_if(bag.begin(), bag.end(), [&](auto &item) { return item["InstanceId"] == identity; });
    check(found != bag.end() && (*found)["WearLoss"] == 9, "Parcel collection preserves exact worn sword");
    fixture.attach(reconnect);
    fixture.reopen();
    check(fixture.load("mail-offline")["document"] == reconnect->document,
          "Collected parcel and equipment persist together after reconnect");
    auto queued = data.mail_rules["Parcel"];
    queued["Item"] = sender->product("IDName00004658", 2);
    queued["Sender"] = "MailSender";
    queued["Date"] = "2026-11-21 00:00";
    for (int i = 0; i < 4; ++i)
        reconnect->character()["Parcels"].push_back(queued);
    reconnect->send_parcels();
    reconnect->take_parcel(4, 0);
    check(reconnect->character()["Parcels"].size() == 4,
          "Only first three original visible parcel slots can be acted on");
    reconnect->take_parcel(1, 2);
    check(reconnect->character()["Parcels"].size() == 3 && !reconnect->character()["Warehouse"].empty(),
          "Parcel can go directly to source warehouse and shifts next visible slot");
    reconnect->character()["Warehouse"] = Json::object();
    for (int i = 1; i <= 18; ++i)
        reconnect->character()["Warehouse"][std::to_string(i)] = {
            {"Name", "IDName00004658"}, {"Amount", 1}, {"InstanceId", uuid()}, {"WearLoss", 0}};
    reconnect->take_parcel(1, 2);
    check(reconnect->character()["Parcels"].size() == 3, "Full warehouse keeps unclaimed parcel safe");
    auto remaining = sender->character()["Bags"]["1"];
    receiver->character()["Parcels"] = Json::array();
    for (int i = 0; i < 12; ++i)
        receiver->character()["Parcels"].push_back(queued);
    sender->send_parcel(1, 2, 1, "MailOnline", "");
    fixture.tick();
    check(fixture.acknowledgements.empty() && sender->character()["Bags"]["1"] == remaining,
          "Full original parcel queue refuses without consuming equipment");
    directory->shutdown();
    check(directory->idle(), "Completed mail has no leaked offline ownership");
    std::cout << "PASS original letters/parcels, multi-recipient atomic delivery, blacklist/caps, offline "
                 "SQL restart, identity, warehouse and original slot limits\n";
}
