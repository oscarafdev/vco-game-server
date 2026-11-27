#include "vco/game/character_appearance.hpp"
#include "vco/protocol/packets.hpp"
#include "vco/diagnostics/protocol_gaps.hpp"
#include "vco/security/login_verifier.hpp"
#include "vco/services/services.hpp"
namespace vco::services {
namespace {
struct Login {
    std::string account;
    Json document = {{"Characters", Json::array()}};
    std::int64_t revision = 0;
    bool entered = false;
    bool checking = false;
};
Json packets(std::vector<Bytes> list) {
    Json result = {{"ok", true}, {"packets", Json::array()}};
    for (auto &body : list)
        result["packets"].push_back(Json::binary(body));
    return result;
}
struct Auth : Service {
    diagnostics::ProtocolGaps diagnostics;
    runtime::RpcServer server;
    asio::steady_timer timer;
    std::shared_ptr<runtime::RpcClient> storage;
    std::unique_ptr<security::LoginVerifier> verifier;
    std::shared_ptr<int> lifetime = std::make_shared<int>(0);
    Json config, creation, catalog, prologue;
    const protocol::ClientVariant variant;
    std::unordered_map<std::string, std::shared_ptr<Login>> sessions;
    std::unordered_map<std::string, std::weak_ptr<runtime::Peer>> owners;
    ~Auth() override {
        lifetime.reset();
        timer.cancel();
        server.handler = {};
        server.close();
    }
    Auth(asio::io_context &io, const Json &settings)
        : diagnostics(settings, "auth"), server(io, settings["Endpoints"]["auth"][1]), timer(io),
          storage(runtime::connect_service(io, settings, "storage")),
          verifier(std::make_unique<security::LoginVerifier>(io, settings, storage)), config(settings),
          creation(read_json("data/game/creation.json")), catalog(read_json("data/game/itemprops.json")),
          prologue(read_json("data/contracts/prologue.json")), variant(protocol::client_variant(settings)) {
        server.handler = [this](Json request, runtime::Reply reply, std::shared_ptr<runtime::Peer> peer) {
            if (!peer->disconnected)
                peer->disconnected = [this, weak = std::weak_ptr<runtime::Peer>(peer)] {
                    auto gone = weak.lock();
                    for (auto it = owners.begin(); it != owners.end();) {
                        if (it->second.lock() != gone) {
                            ++it;
                            continue;
                        }
                        auto found = sessions.find(it->first);
                        if (found != sessions.end()) {
                            if (!found->second->account.empty())
                                release(it->first, found->second->account);
                            sessions.erase(found);
                        }
                        it = owners.erase(it);
                    }
                };
            std::string sid = request.at("session");
            auto found = owners.find(sid);
            if (found != owners.end() && found->second.lock() != peer) {
                reply({{"ok", false}, {"error", "Login session belongs to another gateway transport"}});
                return;
            }
            if (request.at("op") == "packet")
                owners[sid] = peer;
            handle(std::move(request), std::move(reply));
        };
        renew();
    }
    bool current(const std::string &sid, const std::shared_ptr<Login> &login) const {
        auto found = sessions.find(sid);
        return found != sessions.end() && found->second == login;
    }
    void release(const std::string &sid, const std::string &account) {
        storage->request({{"op", "release"}, {"account", account}, {"owner", sid}}, [](Json) {});
    }
    void renew() {
        timer.expires_after(std::chrono::seconds(15));
        timer.async_wait([this](std::error_code error) {
            if (error)
                return;
            for (auto &[sid, login] : sessions)
                if (!login->account.empty() && !login->entered)
                    storage->request({{"op", "renew"}, {"account", login->account}, {"owner", sid}},
                                     [this, sid, login](Json result) {
                                         if (!result.value("ok", false) && current(sid, login)) {
                                             login->account.clear();
                                             login->document = {{"Characters", Json::array()}};
                                         }
                                     });
            renew();
        });
    }
    void shutdown(std::function<void()> complete) override {
        timer.cancel();
        auto remaining = std::make_shared<std::size_t>(1);
        auto done = [remaining, complete](Json) {
            if (--*remaining == 0)
                complete();
        };
        ++*remaining;
        verifier->shutdown([done] { done(Json::object()); });
        for (auto &[sid, login] : sessions)
            if (!login->account.empty()) {
                ++*remaining;
                storage->request({{"op", "release"}, {"account", login->account}, {"owner", sid}}, done);
            }
        sessions.clear();
        owners.clear();
        done(Json::object());
    }
    void commit(std::string sid, std::shared_ptr<Login> login, std::string kind, runtime::Reply reply) {
        storage->request({{"op", "commit"},
                          {"account", login->account},
                          {"owner", sid},
                          {"revision", login->revision},
                          {"document", login->document},
                          {"kind", kind},
                          {"commandId", sid + ":" + std::to_string(login->revision + 1)}},
                         [this, sid, login, reply = std::move(reply)](Json result) {
                             if (!result.value("ok", false)) {
                                 // Re-read the durable snapshot before allowing another character operation.
                                 auto error = result.value("error", std::string{});
                                 int code = error.find("names.name") != std::string::npos ? 3 : 18;
                                 storage->request({{"op", "load"}, {"account", login->account}},
                                                  [this, sid, login, reply, code](Json loaded) {
                                                      if (current(sid, login) && loaded.value("ok", false)) {
                                                          login->document = loaded["document"];
                                                          login->revision = loaded["revision"];
                                                          reply(packets({protocol::Writer(0).u8(code).data}));
                                                      } else
                                                          reply({{"ok", false}});
                                                  });
                                 return;
                             }
                             login->revision = result["revision"];
                             reply(
                                 packets({protocol::character_list(login->document["Characters"], catalog, creation, variant)}));
                         });
    }
    void handle(Json request, runtime::Reply reply) {
        std::string sid = request.at("session"), op = request.at("op");
        if (op == "close") {
            auto found = sessions.find(sid);
            if (found != sessions.end()) {
                auto login = found->second;
                if (!login->account.empty())
                    storage->request({{"op", "release"}, {"account", login->account}, {"owner", sid}},
                                     [](Json) {});
                sessions.erase(found);
            }
            owners.erase(sid);
            reply({{"ok", true}});
            return;
        }
        auto &slot = sessions[sid];
        if (!slot)
            slot = std::make_shared<Login>();
        auto login = slot;
        auto packet = bytes(request.at("body"));
        try {
            packet = protocol::canonical_auth_packet(packet, variant);
            protocol::Reader reader(packet);
            auto id = reader.u16();
            const bool version_report = variant == protocol::ClientVariant::BountyBay && id == 0x17;
            const bool supported = id <= 7 || id == 0x0a || id == 0x13 || version_report;
            if (!supported)
                diagnostics.record("packet", std::to_string(id), "unhandled", {{"Session", sid}}, packet);
            // The beta sends Hello and other control packets before any credentials.
            // They are silent in the reference router and must not become login refusals.
            if (id == 6 || id == 0x0a || id == 0x13 || id == 1 || version_report) {
                reply(packets({}));
                return;
            }
            if (id == 7) {
                reply(packets({protocol::verify_picture()}));
                return;
            }
            if (id == 0) {
                if (login->checking) {
                    reply(packets({protocol::Writer(0).u8(25).data}));
                    return;
                }
                if (!login->account.empty()) {
                    reply(packets({protocol::character_list(login->document["Characters"], catalog, creation, variant)}));
                    return;
                }
                auto name = protocol::decode_identity(packet);
                if (name.empty()) {
                    reply(packets({protocol::Writer(0).u8(1).data}));
                    return;
                }
                auto account = "login:" + name;
                login->checking = true;
                auto weak = std::weak_ptr<int>(lifetime);
                verifier->verify(account, packet, [this, weak, sid, login, account, reply](Json verified) {
                    if (weak.expired()) {
                        reply({{"ok", false}});
                        return;
                    }
                    if (!current(sid, login) || !verified.value("ok", false)) {
                        login->checking = false;
                        reply(packets({protocol::Writer(0).u8(verified.value("code", 1)).data}));
                        return;
                    }
                    storage->request(
                        {{"op", "claimLogin"},
                         {"account", account},
                         {"owner", sid},
                         {"credentialRevision", verified.at("credentialRevision")}},
                        [this, weak, sid, login, account, reply](Json claimed) {
                            if (weak.expired()) {
                                reply({{"ok", false}});
                                return;
                            }
                            if (!claimed.value("ok", false)) {
                                login->checking = false;
                                reply(packets({protocol::Writer(0)
                                                   .u8(claimed.value("reauthenticate", false) ? 1 : 8)
                                                   .data}));
                                return;
                            }
                            if (!current(sid, login)) {
                                release(sid, account);
                                reply({{"ok", false}});
                                return;
                            }
                            login->account = account;
                            storage->request({{"op", "resolveLogin"},
                                              {"account", account},
                                              {"name", account.substr(6)},
                                              {"owner", sid},
                                              {"aliases", config.value("LegacyAccountAliases", Json::object())},
                                              {"characterLimit", protocol::character_slots(variant)},
                                              {"commandId", sid + ":legacy-login"}},
                                             [this, weak, sid, login, account, reply](Json result) {
                                                 if (weak.expired()) {
                                                     reply({{"ok", false}});
                                                     return;
                                                 }
                                                 login->checking = false;
                                                 if (!current(sid, login) || !result.value("ok", false)) {
                                                     release(sid, account);
                                                     login->account.clear();
                                                     reply(packets({protocol::Writer(0).u8(18).data}));
                                                     return;
                                                 }
                                                 login->account = account;
                                                 login->document = result["document"];
                                                 login->revision = result["revision"];
                                                 reply(packets({protocol::character_list(
                                                     login->document["Characters"], catalog, creation, variant)}));
                                             });
                        });
                });
                return;
            }
            if (id == 5) {
                reply(packets({protocol::create_info(creation)}));
                return;
            }
            if (login->account.empty() || login->checking) {
                reply(packets({protocol::Writer(0).u8(1).data}));
                return;
            }
            if (id == 2) {
                int index = reader.seek(0x32).u8();
                if (index >= int(login->document["Characters"].size())) {
                    reply(packets({protocol::Writer(0).u8(18).data}));
                    return;
                }
                login->entered = true;
                reply({{"ok", true},
                       {"enter",
                        {{"account", login->account},
                         {"slot", index},
                         {"scene", login->document["Characters"][index].value("Scene", 0)}}}});
                return;
            }
            if (id == 3 && !login->entered) {
                auto name = reader.seek(2).fixed(32);
                auto choices = reader.take(6);
                int count = reader.u8();
                Json skills = Json::array();
                for (int i = 0; i < count; ++i) {
                    int skill = reader.u8(), level = reader.u8();
                    skills.push_back({{"Id", skill}, {"Level", level}});
                }
                bool valid = !name.empty() && name.size() <= 16 &&
                             std::all_of(name.begin(), name.end(), [](unsigned char c) {
                                 return (std::isalnum(c) && c < 128) || c == '_';
                             });
                if (!valid || login->document["Characters"].size() >= protocol::character_slots(variant)) {
                    reply(packets({protocol::Writer(0).u8(valid ? 18 : 9).data}));
                    return;
                }
                auto pick = [&](const char *table, int index) -> Json {
                    return creation[table][index < int(creation[table].size()) ? index : 0];
                };
                auto role = pick("Roles", choices[1]);
                auto face = pick("Faces", choices[2]);
                auto body = creation["Bodies"][0];
                Json character = {
                    {"Name", name},
                    {"Role", role["Id"]},
                    {"Face", face["Id"]},
                    {"Body", body["Id"]},
                    {"Hair", choices[3]},
                    {"HairColor", choices[4]},
                    {"City", pick("Cities", choices[5]).at("Id")},
                    {"Skills", skills},
                    {"Money", -1},
                    {"Sailors", 10}};
                game::normalize_character_appearance(character, creation);
                if (prologue.value("Enabled", false)) {
                    character["Prologue"] = {{"Step", "Captain"},
                                             {"ShipReceived", false},
                                             {"CannonsReceived", false},
                                             {"AmmunitionPurchased", false}};
                    character["Scene"] = prologue["DeckScene"];
                    character["Position"] = prologue["DeckSpawn"];
                    character["Money"] = 0;
                    character["Sailors"] = 0;
                    character["CannonsLeft"] = 0;
                    character["CannonsRight"] = 0;
                    character["Ammunition"] = Json::object();
                }
                login->document["Characters"].push_back(character);
                commit(sid, login, "character-created", std::move(reply));
                return;
            }
            if (id == 4 && !login->entered) {
                auto name = reader.seek(2).fixed(32);
                auto &characters = login->document["Characters"];
                auto it = std::find_if(characters.begin(), characters.end(),
                                       [&](auto &c) { return c["Name"] == name; });
                if (it == characters.end()) {
                    reply(packets({protocol::Writer(0).u8(18).data}));
                    return;
                }
                characters.erase(it);
                commit(sid, login, "character-deleted", std::move(reply));
                return;
            }
            reply(packets({}));
        } catch (const std::exception &) {
            const auto opcode = packet.size() >= 2 ? packet[0] | (packet[1] << 8) : -1;
            diagnostics.record("packet", std::to_string(opcode), "processing_error",
                               {{"Session", sid}, {"PacketBytes", packet.size()}, {"CredentialBodyOmitted", opcode == 0}},
                               opcode == 0 ? std::span<const std::uint8_t>{} : std::span(packet));
            throw;
        }
    }
};
} // namespace
ServiceLifetime auth(asio::io_context &io, const Json &config) {
    return std::make_shared<Auth>(io, config);
}
} // namespace vco::services
