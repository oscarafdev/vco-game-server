#include "vco/game/command_arguments.hpp"
#include "vco/game/player.hpp"
namespace vco::game {
bool Player::mail_command(const std::vector<std::string> &w) {
    auto join = [&](std::size_t from) {
        std::string text;
        for (auto i = from; i < w.size(); ++i) {
            if (i > from)
                text += ' ';
            text += w[i];
        }
        return text;
    };
    if (w[0] == "RecvSM") {
        receive_mail();
        return true;
    }
    if ((w[0] == "SaveSM" || w[0] == "RemoveSM") && w.size() == 2) {
        auto id = integer_argument(w[1]);
        if (!id)
            return false;
        if (w[0] == "SaveSM")
            keep_letter(*id);
        else
            discard_letter(*id);
        return true;
    }
    if (w[0] == "SendSM" && w.size() >= 4) {
        auto view = integer_argument(w[1]), slot = integer_argument(w[2]);
        if (!view || !slot)
            return false;
        send_letter(*view, *slot, w[3], join(4));
        return true;
    }
    if (w[0] == "SendItem" && w.size() >= 5) {
        auto view = integer_argument(w[1]), slot = integer_argument(w[2]), amount = integer_argument(w[3]);
        if (!view || !slot || !amount)
            return false;
        send_parcel(*view, *slot, *amount, w[4], join(5));
        return true;
    }
    if (w[0] == "GetRecvItem" && w.size() == 3) {
        auto values = integer_arguments(w, 2);
        if (!values)
            return false;
        take_parcel((*values)[0], (*values)[1]);
        return true;
    }
    return false;
}
} // namespace vco::game
