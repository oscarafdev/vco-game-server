#include "vco/security/login_verifier.hpp"
#include "vco/security/password_verifier.hpp"
#include <openssl/crypto.h>
namespace vco::security {
struct LoginVerifier::State : std::enable_shared_from_this<State> {
    asio::io_context &io;
    asio::thread_pool workers{2};
    std::shared_ptr<runtime::RpcClient> storage;
    const bool development;
    const Json dummy = make_password_verifier(protocol::PasswordDigest{});
    std::size_t pending = 0;
    bool closing = false;
    std::function<void()> drained;
    State(asio::io_context &io, bool development, std::shared_ptr<runtime::RpcClient> storage)
        : io(io), storage(std::move(storage)), development(development) {}
    void finish(runtime::Reply reply, Json result) {
        --pending;
        reply(std::move(result));
        if (closing && !pending && drained) {
            auto done = std::move(drained);
            done();
        }
    }
    void stop(std::function<void()> complete) {
        closing = true;
        if (!pending)
            complete();
        else
            drained = std::move(complete);
    }
    void verify(const std::string &account, const Bytes &packet, runtime::Reply reply) {
        if (closing || pending >= 32) {
            reply({{"ok", false}, {"code", 25}});
            return;
        }
        ++pending;
        auto self = shared_from_this();
        storage->request({{"op", "credential"}, {"account", account}}, [self, packet,
                                                                        reply = std::move(reply)](
                                                                           Json stored) mutable {
            if (self->closing || !stored.value("ok", false)) {
                self->finish(std::move(reply), {{"ok", false}, {"code", 25}});
                return;
            }
            const bool found = stored.value("found", false);
            if (!found && self->development) {
                self->finish(std::move(reply), {{"ok", true}, {"credentialRevision", 0}});
                return;
            }
            std::optional<protocol::PasswordDigest> digest;
            try {
                digest = protocol::decode_password(packet);
            } catch (const std::exception &) {
                self->finish(std::move(reply), {{"ok", false}, {"code", 1}});
                return;
            }
            if (!digest) {
                self->finish(std::move(reply), {{"ok", false}, {"code", 1}});
                return;
            }
            auto record = found ? stored.value("verifier", Json::object()) : self->dummy;
            const auto revision = stored.value("revision", std::int64_t{0});
            asio::post(self->workers, [self, digest = *digest, record = std::move(record), found, revision,
                                       reply = std::move(reply)]() mutable {
                bool matched = false;
                try {
                    matched = verify_password(digest, record) && found;
                } catch (const std::exception &) {
                    // Invalid records or crypto failures always refuse authentication.
                }
                OPENSSL_cleanse(digest.data(), digest.size());
                asio::post(self->io, [self, matched, revision, reply = std::move(reply)]() mutable {
                    self->finish(std::move(reply), matched && !self->closing
                                                       ? Json{{"ok", true}, {"credentialRevision", revision}}
                                                       : Json{{"ok", false}, {"code", 1}});
                });
            });
        });
    }
};
LoginVerifier::LoginVerifier(asio::io_context &io, const Json &config,
                             std::shared_ptr<runtime::RpcClient> storage) {
    const auto policy = config.value("Authentication", Json::object());
    if (!policy.is_object())
        throw std::invalid_argument("Authentication must be an object");
    const auto mode = policy.value("Mode", std::string("password"));
    if (mode != "password" && mode != "development")
        throw std::invalid_argument("Authentication.Mode must be password or development");
    state_ = std::make_shared<State>(io, mode == "development", std::move(storage));
}
LoginVerifier::~LoginVerifier() {
    state_->closing = true;
    state_->workers.join();
}
void LoginVerifier::verify(const std::string &account, const Bytes &packet, runtime::Reply reply) {
    state_->verify(account, packet, std::move(reply));
}
void LoginVerifier::shutdown(std::function<void()> complete) {
    state_->stop(std::move(complete));
}
} // namespace vco::security
