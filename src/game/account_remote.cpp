#include "vco/game/account_directory.hpp"
namespace vco::game {
namespace {
struct RemoteAccount final : AccountActor {
    int active_slot = 0;
    Json notifications = Json::array();
    std::function<void(Json)> release;
    std::optional<int> active_character() const override {
        return active_slot;
    }
    void send(Bytes packet) override {
        if (notifications.size() >= 256)
            throw std::length_error("Remote account notification mailbox full");
        notifications.push_back(Json::binary(packet));
    }
    ~RemoteAccount() override {
        if (release)
            release(std::move(notifications));
    }
};
} // namespace
void AccountDirectory::resolve_remote(std::shared_ptr<Lookup> lookup, const std::string &account) {
    auto self = shared_from_this();
    remote_({{"op", "reserve"}, {"account", account}}, [self, lookup, account](Json descriptor) {
        if (!descriptor.value("ok", false)) {
            self->finish(lookup, "The recipient's account is busy. Try again.");
            return;
        }
        auto actor = std::make_shared<RemoteAccount>();
        actor->account = account;
        actor->session = descriptor.at("session");
        actor->lease_token = descriptor.at("owner");
        actor->revision = descriptor.at("revision");
        actor->document = descriptor.at("document");
        actor->active_slot = descriptor.at("activeSlot");
        actor->release = [weak = std::weak_ptr<AccountDirectory>(self),
                          descriptor = Json{{"zone", descriptor.at("zone")},
                                            {"account", account},
                                            {"owner", actor->lease_owner()}}](Json notifications) {
            if (auto directory = weak.lock())
                directory->release_remote(descriptor, std::move(notifications));
        };
        self->leased_[account] = actor;
        self->address(lookup, actor);
    });
}
void AccountDirectory::release_remote(Json descriptor, Json notifications) {
    ++releasing_;
    descriptor["op"] = "finish";
    descriptor["notifications"] = std::move(notifications);
    auto self = shared_from_this();
    remote_(std::move(descriptor), [self](Json result) {
        if (!result.value("ok", false))
            log("zone", "Remote account completion unconfirmed; owner recovery remains active");
        --self->releasing_;
    });
}
} // namespace vco::game
