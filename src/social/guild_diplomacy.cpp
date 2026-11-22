#include "vco/social/guild_engine.hpp"
namespace vco::social {
void GuildEngine::relate(int command, const std::string &wanted) {
    auto guild = require(3, "Only the leader and vice leaders conduct diplomacy.");
    if (!guild)
        return;
    auto other = find(wanted);
    if (!other || guild == other) {
        say("Select another guild.");
        return;
    }
    auto own = guild->at("Name").get<std::string>(), peer = other->at("Name").get<std::string>();
    auto &relations = guild->at("Relations");
    int state = relations.contains(peer) ? relations.at(peer).get<int>() : 8;
    auto change = [&](int mine, int theirs, const std::string &news) {
        if (mine == 8)
            guild->at("Relations").erase(peer);
        else
            guild->at("Relations")[peer] = mine;
        if (theirs == 8)
            other->at("Relations").erase(own);
        else
            other->at("Relations")[own] = theirs;
        if (!news.empty()) {
            auto message = own + " and " + peer + " " + news + ".";
            tell(*guild, message);
            tell(*other, message);
        }
    };
    switch (command) {
    case 0:
        switch (state) {
        case 7:
        case 4:
            change(2, 2, "are now allies");
            break;
        case 8:
            change(6, 7, "");
            tell(*other, "The guild " + own + " proposes an alliance.");
            say("You proposed an alliance to " + peer + ".");
            break;
        case 5:
        case 1:
            change(3, 4, "");
            tell(*other, "The hostile guild " + own + " proposes an alliance.");
            say("You proposed an alliance to " + peer + ".");
            break;
        case 2:
            say(peer + " is already your ally.");
            break;
        default:
            say("Your alliance request to " + peer + " is still open.");
            break;
        }
        break;
    case 1:
        switch (state) {
        case 6:
        case 7:
            change(8, 8, "dropped the alliance request");
            break;
        case 3:
        case 4:
            change(5, 5, "dropped the alliance request");
            break;
        case 2:
            change(8, 8, "ended their alliance");
            break;
        default:
            say("There is no open request with " + peer + ".");
            break;
        }
        break;
    case 2:
        if (state == 5 || state == 1)
            say(peer + " is already hostile.");
        else
            change(5, 5, "are now hostile");
        break;
    case 3:
        if (state == 1)
            say("You are already at war with " + peer + ".");
        else
            change(1, 1, "are now at war");
        break;
    default:
        say("Unknown diplomatic action.");
        break;
    }
}
} // namespace vco::social
