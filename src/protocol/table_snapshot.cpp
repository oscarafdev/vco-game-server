#include "vco/protocol/table_snapshot.hpp"
namespace vco::protocol {
std::vector<Bytes> TableSnapshot::replace(const Packets &packets, const Json &next) {
    std::vector<Bytes> output;
    std::size_t prefix = 0;
    while (prefix < rows_.size() && prefix < next.size() && rows_[prefix][0] == next[prefix][0]) {
        if (rows_[prefix].size() != next[prefix].size())
            throw std::invalid_argument("Journal row width changed");
        for (std::size_t column = 1; column < next[prefix].size(); ++column)
            if (rows_[prefix][column] != next[prefix][column])
                output.push_back(packets.table_cell(name_, prefix, column, next[prefix][column]));
        ++prefix;
    }
    for (std::size_t index = rows_.size(); index > prefix; --index) {
        int id = 0;
        for (auto &table : packets.tables())
            if (table["Name"] == name_) {
                id = table["Id"];
                break;
            }
        output.push_back(Writer(0x24).u8(id).u16(index - 1).data);
    }
    if (prefix < next.size()) {
        Json suffix = Json::array();
        for (std::size_t index = prefix; index < next.size(); ++index)
            suffix.push_back(next[index]);
        output.push_back(packets.table_rows(name_, suffix));
    }
    rows_ = next;
    return output;
}
} // namespace vco::protocol
