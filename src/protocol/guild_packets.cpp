#include "vco/protocol/guild_packets.hpp"
namespace vco::protocol::guild {
namespace {
std::string join(const Json &values) {
    std::string text;
    bool first = true;
    for (auto &value : values) {
        if (!first)
            text += '\b';
        first = false;
        text += cell(value.is_null() ? "" : value.get<std::string>());
    }
    return text;
}
} // namespace
std::string cell(const std::string &text) {
    auto value = trim_text(ui_line(text));
    return value.empty() ? "-" : value;
}
Bytes show_create() {
    return script("ShowCreateCons");
}
Bytes show_all() {
    return script("ShowAllCons");
}
Bytes clear(int list) {
    return script("ct " + std::to_string(list));
}
Bytes remove(int list, const std::string &key) {
    return script("dt " + std::to_string(list) + '\b' + cell(key));
}
std::vector<Bytes> rows(int list, const Json &values) {
    std::vector<Bytes> packets;
    for (std::size_t start = 0; start < values.size(); start += RowsPerMessage) {
        auto text = "ut " + std::to_string(list);
        for (std::size_t i = start; i < values.size() && i < start + RowsPerMessage; ++i)
            for (auto &value : values[i]) {
                text += '\b';
                text += cell(value.is_null() ? "" : value.get<std::string>());
            }
        packets.push_back(script(text));
    }
    return packets;
}
Bytes detail(const Json &value, int member_limit) {
    return script("ConsDetail " +
                  join(Json::array({value.at("ApplyClosed").get<bool>() ? "1" : "0",
                                    std::to_string(value.at("Flag").get<int>()), value.at("Tenet"),
                                    value.at("Name"), std::to_string(value.at("Members").size()),
                                    std::to_string(member_limit), std::to_string(value.at("Fund").get<int>()),
                                    value.at("Headquarters"), std::to_string(value.at("Commerce").get<int>()),
                                    std::to_string(value.at("Industry").get<int>()),
                                    std::to_string(value.at("Level").get<int>())})));
}
Bytes applicants(const Json &names) {
    Json values = Json::array({std::to_string(names.size())});
    for (auto &name : names)
        values.push_back(name);
    return script("ConsAllApplicant " + join(values));
}
Bytes show_department(const std::string &applicant, const std::string &department,
                      const std::string &explanation) {
    return script("ShowCreateDept " + join(Json::array({applicant, department, explanation})));
}
} // namespace vco::protocol::guild
