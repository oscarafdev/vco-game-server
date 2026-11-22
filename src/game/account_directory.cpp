#include "vco/game/account_directory.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
namespace {
struct LeasedAccount final : AccountActor {
    std::function<void()> release;
    ~LeasedAccount() override {
        if (release)
            release();
    }
};
} // namespace
void AccountDirectory::resolve(std::vector<std::string> names, Resolved complete) {
    if (closing_ || names.empty() || names.size() > 32 || pending_.size() >= 128) {
        complete({}, "Character directory unavailable");
        return;
    }
    pending_.push_back(std::make_shared<Lookup>(Lookup{std::move(names), {}, std::move(complete), 0}));
    start();
}
void AccountDirectory::start() {
    if (working_ || pending_.empty())
        return;
    working_ = true;
    next(pending_.front());
}
void AccountDirectory::finish(std::shared_ptr<Lookup> lookup, std::string error) {
    if (pending_.empty() || pending_.front() != lookup)
        throw std::runtime_error("Directory completion out of order");
    pending_.pop_front();
    auto complete = std::move(lookup->complete);
    if (!error.empty())
        lookup->targets.clear();
    complete(std::move(lookup->targets), std::move(error));
    working_ = false;
    start();
}
void AccountDirectory::address(std::shared_ptr<Lookup> lookup, const std::shared_ptr<AccountActor> &actor) {
    if (closing_ || actor->leaving || actor->delegated || !actor->fault.empty()) {
        finish(lookup, "Character account unavailable");
        return;
    }
    auto &characters = actor->document.at("Characters");
    for (std::size_t i = 0; i < characters.size(); ++i)
        if (protocol::equal_text(characters[i].value("Name", std::string{}),
                                 lookup->names.at(lookup->index))) {
            lookup->targets.push_back({actor, int(i)});
            ++lookup->index;
            next(lookup);
            return;
        }
    finish(lookup, "Character no longer exists");
}
void AccountDirectory::next(std::shared_ptr<Lookup> lookup) {
    if (closing_) {
        finish(lookup, "Character directory is closing");
        return;
    }
    if (lookup->index == lookup->names.size()) {
        finish(lookup);
        return;
    }
    auto name = lookup->names[lookup->index];
    // An account may have another character connected. Reuse that owner's entire document.
    for (auto &p : data_.world->players())
        for (auto &character : p->document["Characters"])
            if (protocol::equal_text(character.value("Name", std::string{}), name)) {
                address(lookup, p);
                return;
            }
    auto self = shared_from_this();
    request_({{"op", "findCharacter"}, {"name", name}}, [self, lookup, name](Json found) {
        if (!found.value("ok", false) || !found.value("found", false)) {
            self->finish(lookup, "Nobody called " + name + " is known here.");
            return;
        }
        if (self->closing_) {
            self->finish(lookup, "Character directory is closing");
            return;
        }
        std::string account = found.at("account");
        for (auto &p : self->data_.world->players())
            if (p->account == account) {
                self->address(lookup, p);
                return;
            }
        if (auto current = self->leased_[account].lock()) {
            self->address(lookup, current);
            return;
        }
        auto actor = std::make_shared<LeasedAccount>();
        actor->account = account;
        actor->session = "directory/" + uuid();
        // Even an ambiguous claim is released with its unique owner token. It cannot release another session.
        actor->release = [weak = std::weak_ptr<AccountDirectory>(self), account,
                          owner = actor->lease_owner()] {
            if (auto directory = weak.lock())
                directory->release(account, owner);
        };
        self->request_({{"op", "claim"}, {"account", account}, {"owner", actor->lease_owner()}},
                       [self, lookup, actor](Json claimed) {
                           if (!claimed.value("ok", false)) {
                               if (self->remote_)
                                   self->resolve_remote(lookup, actor->account);
                               else
                                   self->finish(lookup, "The recipient's account is busy. Try again.");
                               return;
                           }
                           self->request_({{"op", "load"}, {"account", actor->account}},
                                          [self, lookup, actor](Json loaded) {
                                              if (!loaded.value("ok", false)) {
                                                  self->finish(
                                                      lookup, "The recipient's account could not be loaded.");
                                                  return;
                                              }
                                              actor->document = loaded.at("document");
                                              actor->revision = loaded.at("revision");
                                              self->leased_[actor->account] = actor;
                                              self->address(lookup, actor);
                                          });
                       });
    });
}
void AccountDirectory::release(const std::string &account, const std::string &owner) {
    ++releasing_;
    auto self = shared_from_this();
    request_({{"op", "release"}, {"account", account}, {"owner", owner}}, [self](Json result) {
        if (!result.value("ok", false))
            log("zone", "Offline account lease release failed; expiration remains active");
        --self->releasing_;
    });
}
} // namespace vco::game
