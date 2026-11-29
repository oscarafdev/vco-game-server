#include "vco/game/player.hpp"
namespace vco::game {
namespace {
Json letter_row(const Json &letter) {
    return {letter["Id"],     letter.value("Saved", false) ? 1 : 0,
            letter["Sender"], letter["PaperType"],
            letter["Date"],   letter["Content"]};
}
} // namespace
void Player::mail_state() {
    Json rows = Json::array();
    for (auto &letter : character()["Letters"])
        if (letter.value("Delivered", false))
            rows.push_back(letter_row(letter));
    for (auto &packet : letter_table.replace(data.packets, rows))
        send(std::move(packet));
    announce_letters();
    if (!character()["Parcels"].empty()) {
        send_parcels();
        send(protocol::script("HaveRecvItem"));
    }
}
void Player::announce_letters() {
    auto &letters = character()["Letters"];
    auto waiting = std::count_if(letters.begin(), letters.end(),
                                 [](auto &letter) { return !letter.value("Delivered", false); });
    if (waiting > 0)
        send(protocol::script("HaveSM " + std::to_string(waiting)));
}
void Player::receive_mail() {
    bool arrived = false;
    for (auto &letter : character()["Letters"])
        if (!letter.value("Delivered", false)) {
            letter["Delivered"] = true;
            arrived = true;
        }
    if (arrived) {
        Json rows = Json::array();
        for (auto &letter : character()["Letters"])
            if (letter.value("Delivered", false))
                rows.push_back(letter_row(letter));
        for (auto &packet : letter_table.replace(data.packets, rows))
            send(std::move(packet));
        send(protocol::script("GotSM"));
        dirty = true;
    }
    if (!character()["Parcels"].empty()) {
        send_parcels();
        send(protocol::script("mail"));
    } else if (!arrived)
        send(protocol::system_message(data.text("mail.none", "There is no mail for you.")));
}
void Player::keep_letter(int id) {
    for (auto &letter : character()["Letters"])
        if (letter["Id"] == id) {
            letter["Saved"] = true;
            dirty = true;
            return;
        }
}
void Player::discard_letter(int id) {
    auto &letters = character()["Letters"];
    auto count = letters.size();
    letters.erase(
        std::remove_if(letters.begin(), letters.end(), [&](auto &letter) { return letter["Id"] == id; }),
        letters.end());
    if (count != letters.size())
        dirty = true;
}
void Player::send_parcels() {
    Json items = Json::object(), rows = Json::array();
    auto &parcels = character()["Parcels"];
    auto count = std::min<std::size_t>(data.mail_rules["ParcelSlots"].get<int>(), parcels.size());
    for (std::size_t i = 0; i < count; ++i) {
        auto &parcel = parcels[i];
        int slot = i + 1;
        items[std::to_string(slot)] = data.item_properties(parcel["Item"], slot);
        rows.push_back({parcel["Sender"], parcel["Date"], parcel["Message"], slot});
    }
    for (auto &packet : parcel_view.replace(data.packets, items))
        send(std::move(packet));
    for (auto &packet : parcel_table.replace(data.packets, rows))
        send(std::move(packet));
}
} // namespace vco::game
