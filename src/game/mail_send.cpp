#include "vco/game/items.hpp"
#include "vco/game/mail_delivery.hpp"
#include "vco/game/player.hpp"
#include "vco/game/world.hpp"
namespace vco::game {
namespace {
std::string delivery_problem(const Json &record, const std::string &sender, const Json &rules, bool parcel) {
    if (record.contains("Blacklist") && std::find(record["Blacklist"].begin(), record["Blacklist"].end(),
                                                  sender) != record["Blacklist"].end())
        return record["Name"].get<std::string>() +
               (parcel ? " does not accept your parcels." : " does not accept your letters.");
    auto field = parcel ? "Parcels" : "Letters";
    if (record.contains(field) &&
        record[field].size() >= rules[parcel ? "MostParcels" : "MostLetters"].get<std::size_t>())
        return parcel ? record["Name"].get<std::string>() + " has too many parcels waiting."
                      : "The message book of " + record["Name"].get<std::string>() + " is full.";
    return {};
}
} // namespace
void Player::send_letter(int view, int slot, const std::string &recipients, std::string content) {
    auto key = std::to_string(slot);
    auto &bag = character()["Items"];
    if (view != 3 || !bag.contains(key) || bag[key]["Name"] != data.mail_rules["Paper"]["Name"] ||
        bag[key].value("Amount", 1) < 1) {
        send(protocol::system_message(
            data.text("mail.needPaper", "You need letter paper to write a letter.")));
        return;
    }
    std::vector<std::string> names;
    std::size_t start = 0;
    while (start < recipients.size()) {
        auto end = recipients.find(';', start);
        if (end == std::string::npos)
            end = recipients.size();
        auto name = protocol::trim_text(recipients.substr(start, end - start));
        if (!name.empty() && std::none_of(names.begin(), names.end(),
                                          [&](auto &other) { return protocol::equal_text(name, other); }))
            names.push_back(name);
        start = end + 1;
    }
    if (names.empty() || names.size() > data.mail_rules["MostRecipients"].get<std::size_t>()) {
        send(protocol::system_message("A letter can go to at most " +
                                      std::to_string(data.mail_rules["MostRecipients"].get<int>()) +
                                      " names, separated by semicolons without spaces."));
        return;
    }
    if (!resolve_characters) {
        send(protocol::system_message(
            data.text("mail.directoryUnavailable", "The mail directory is unavailable.")));
        return;
    }
    auto self = data.world->player(session);
    auto expected = bag[key];
    resolve_characters(std::move(names), [self, key, slot, expected,
                                          content = std::move(content)](auto targets, std::string error) {
        if (!error.empty()) {
            if (!self->leaving)
                self->send(protocol::system_message(error));
            return;
        }
        auto participants = delivery_accounts(self, targets);
        ActorOperation operation{
            participants, "letter",
            [self, key, slot, expected, content, targets] {
                auto &bag = self->character()["Items"];
                if (!bag.contains(key) || !Items::same_state(bag[key], expected) ||
                    bag[key].value("Amount", 1) < 1)
                    return false;
                auto sender = self->character()["Name"].get<std::string>();
                for (auto &target : targets) {
                    auto problem = delivery_problem(target.character(), sender, self->data.mail_rules, false);
                    if (!problem.empty()) {
                        self->send(protocol::system_message(problem));
                        return false;
                    }
                }
                auto shortened =
                    protocol::truncate_latin1(content, self->data.mail_rules["Paper"]["MaxLength"]);
                if (shortened != content)
                    self->send(protocol::system_message(
                        "Input no more than " +
                        std::to_string(self->data.mail_rules["Paper"]["MaxLength"].get<int>()) +
                        " characters: your letter was shortened."));
                auto date = mail_date();
                for (auto &target : targets) {
                    auto &record = target.character();
                    auto letter = self->data.mail_rules["Letter"];
                    auto id = record.value("NextLetterId", 1);
                    if (id < 1 || id == 2147483647)
                        throw std::runtime_error("Letter identifier exhausted");
                    letter["Id"] = id;
                    record["NextLetterId"] = id + 1;
                    letter["Sender"] = sender;
                    letter["PaperType"] = self->data.mail_rules["Paper"]["PaperType"];
                    letter["Date"] = date;
                    letter["Content"] = shortened;
                    if (!record.contains("Letters") || record["Letters"].is_null())
                        record["Letters"] = Json::array();
                    record["Letters"].push_back(std::move(letter));
                }
                auto before = self->character();
                if (!Items(self->data, self->character()).take(3, slot, 1))
                    throw std::runtime_error("Validated letter paper disappeared");
                self->sync_inventory(before);
                return true;
            },
            [self, targets](bool success) {
                if (!success)
                    return;
                std::string names;
                for (auto &target : targets) {
                    if (!names.empty())
                        names += ", ";
                    names += target.character()["Name"].template get<std::string>();
                }
                self->send(protocol::system_message("Your letter to " + names + " has been sent."));
                notify_delivery(targets, false);
            }};
        if (!self->transact || !self->transact(std::move(operation)))
            self->send(protocol::system_message(
                self->data.text("mail.letterFailed", "The letter could not be sent. Try again.")));
    });
}
void Player::send_parcel(int view, int slot, int amount, const std::string &recipient, std::string message) {
    if (leaving || properties.value("HP", 0) <= 0 || trading() || stall.open)
        return;
    if (view != 1 && view != 2 && view != 3) {
        send(protocol::system_message(data.text("mail.cannotMail", "That cannot be mailed.")));
        return;
    }
    auto &bag = Items(data, character()).slots(view);
    auto key = std::to_string(slot);
    if (!bag.contains(key) || amount <= 0 || amount > bag[key].value("Amount", 1)) {
        send(protocol::system_message(data.text("mail.cannotMail", "That cannot be mailed.")));
        return;
    }
    if (!resolve_characters) {
        send(protocol::system_message(
            data.text("mail.directoryUnavailable", "The mail directory is unavailable.")));
        return;
    }
    auto self = data.world->player(session);
    auto expected = bag[key];
    resolve_characters({recipient}, [self, view, slot, key, amount, expected,
                                     message = std::move(message)](auto targets, std::string error) {
        if (!error.empty()) {
            if (!self->leaving)
                self->send(protocol::system_message(error));
            return;
        }
        if (targets.size() != 1)
            throw std::runtime_error("Invalid parcel directory result");
        ActorOperation operation{
            delivery_accounts(self, targets), "parcel",
            [self, view, slot, key, amount, expected, message, targets] {
                if (self->properties.value("HP", 0) <= 0 || self->trading() || self->stall.open)
                    return false;
                Items items(self->data, self->character());
                auto &bag = items.slots(view);
                if (!bag.contains(key) || !Items::same_state(bag[key], expected) ||
                    bag[key].value("Amount", 1) < amount)
                    return false;
                auto problem = delivery_problem(targets[0].character(), self->character()["Name"],
                                                self->data.mail_rules, true);
                if (!problem.empty()) {
                    self->send(protocol::system_message(problem));
                    return false;
                }
                auto parcel = self->data.mail_rules["Parcel"];
                parcel["Sender"] = self->character()["Name"];
                parcel["Date"] = mail_date();
                parcel["Message"] =
                    protocol::truncate_latin1(message, self->data.mail_rules["ParcelMessageLength"]);
                parcel["View"] = view;
                parcel["Item"] = Items::clone(bag[key], amount);
                if (!self->cursor.item.is_null() && self->cursor.item["Name"] == bag[key]["Name"])
                    self->set_hand();
                auto before = self->character();
                if (!items.take(view, slot, amount))
                    throw std::runtime_error("Validated parcel disappeared");
                self->sync_inventory(before);
                auto &record = targets[0].character();
                if (!record.contains("Parcels") || record["Parcels"].is_null())
                    record["Parcels"] = Json::array();
                record["Parcels"].push_back(std::move(parcel));
                return true;
            },
            [self, targets](bool success) {
                if (!success)
                    return;
                self->send(protocol::Writer(0x17).data);
                self->send(protocol::system_message(
                    "Your parcel for " + targets[0].character()["Name"].template get<std::string>() +
                    " is on its way."));
                notify_delivery(targets, true);
            }};
        if (!self->transact || !self->transact(std::move(operation)))
            self->send(protocol::system_message(
                self->data.text("mail.parcelFailed", "The parcel could not be sent. Try again.")));
    });
}
} // namespace vco::game
