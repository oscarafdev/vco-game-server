#include "vco/game/command_arguments.hpp"
#include "vco/social/guild_engine.hpp"
namespace vco::social {
GuildResult GuildEngine::execute(const std::vector<std::string> &words) {
    result_ = {};
    if (words.empty())
        return result_;
    const auto &command = words[0];
    auto rest = [&](std::size_t start) {
        std::string value;
        for (auto i = start; i < words.size(); ++i) {
            if (i > start)
                value += ' ';
            value += words[i];
        }
        return value;
    };
    auto numeric = [&](std::size_t index) {
        return index < words.size() ? game::integer_argument(words[index]) : std::optional<int>{};
    };
    auto second = numeric(1), third = numeric(2);
    result_.handled = true;
    if (command == "CreateCons" && words.size() >= 3 && third)
        create(words[1], *third, rest(3));
    else if (command == "JoinCons" && words.size() == 2)
        apply(words[1]);
    else if (command == "ProcessConsApply" && words.size() == 3 && (words[2] == "0" || words[2] == "1"))
        decide(words[1], words[2] == "1");
    else if (command == "ConsFireOut" && words.size() == 2)
        expel(words[1]);
    else if (command == "ConsQuit")
        quit();
    else if (command == "ConsDismiss")
        dismiss();
    else if (command == "CloseConsApply" && words.size() == 2 && (words[1] == "0" || words[1] == "1"))
        close_apply(words[1] == "1");
    else if (command == "SetConsTenet")
        tenet(rest(1));
    else if (command == "SetConsDuty" && words.size() == 3 && third)
        duty(words[1], *third);
    else if (command == "TransferConsProffer" && words.size() == 3 && third)
        contribution(words[1], *third);
    else if (command == "ApplyConsDept" && words.size() >= 2)
        apply_department(words[1], rest(2));
    else if (command == "CreateConsDept" && words.size() == 4 && (words[3] == "0" || words[3] == "1"))
        decide_department(words[1], words[2], words[3] == "1");
    else if (command == "SetConsDept" && (words.size() == 2 || words.size() == 3))
        set_department(words[1], words.size() == 3 ? words[2] : "");
    else if (command == "CloseConsDept" && words.size() == 2)
        close_department(words[1]);
    else if (command == "ConsRelationCmd" && words.size() == 3 && second)
        relate(*second, words[2]);
    else if (command == "ChangeConsWarState")
        say("Guild battles are not available on this server.");
    else if (command == "BeforeConsBid" || command == "ReferConsTaskItem")
        say("Guild tasks are not available on this server.");
    else
        result_.handled = false;
    return result_;
}
} // namespace vco::social
