#pragma once
#include "vco/game/player.hpp"
#include <map>
#include <set>
// A small independent native-table consumer verifies the state seen by the client,
// including row deletion/reordering. It never reads the server's snapshot internals.
class TableClientFixture {
    vco::Json definitions_;
    std::map<std::string, vco::Json> rows_;
    static bool journal(const std::string &name) {
        return name == "Task_Accepted" || name == "Task_Completed" || name == "Task_Record";
    }
    static vco::Json value(vco::protocol::Reader &reader, const vco::Json &column) {
        auto type = column.at("Type").get<std::string>();
        if (type == "U32")
            return reader.u32();
        if (type == "String") {
            auto count = reader.u8();
            return vco::protocol::utf8(reader.take(count));
        }
        throw std::runtime_error("Unexpected original journal column type");
    }

  public:
    explicit TableClientFixture(vco::Json definitions = vco::read_json("data/contracts/tables.json"))
        : definitions_(std::move(definitions)) {
        for (const auto &name :
             {"Task_Accepted", "Task_Completed", "Task_Record", "Skill", "MakingItem", "ints"})
            rows_.emplace(name, vco::Json::array());
        for (const auto &table : definitions_)
            if (table.at("Name") == "Task_Attached")
                rows_.emplace("Task_Attached", vco::Json::array());
    }
    const vco::Json &rows(const std::string &name) const {
        return rows_.at(name);
    }
    int consume(vco::game::Player &player) {
        int changes = 0;
        for (auto &packet : player.output) {
            vco::protocol::Reader reader(packet);
            int opcode = reader.u16();
            if (opcode == 4) {
                for (auto &[name, rows] : rows_) {
                    (void)name;
                    rows = vco::Json::array();
                }
                continue;
            }
            if (opcode != 0x23 && opcode != 0x24 && opcode != 0x25 && opcode != 0x29)
                continue;
            int id = reader.u8();
            auto table = std::find_if(definitions_.begin(), definitions_.end(),
                                      [&](const vco::Json &entry) { return entry.at("Id") == id; });
            if (table == definitions_.end())
                throw std::runtime_error("Unknown native table id");
            auto name = table->at("Name").get<std::string>();
            if (!rows_.contains(name))
                continue;
            if (journal(name) && opcode == 0x29)
                throw std::runtime_error("A journal clear destroys native window bindings");
            auto &rows = rows_.at(name);
            auto &columns = table->at("Columns");
            ++changes;
            if (opcode == 0x29)
                rows = vco::Json::array();
            if (opcode == 0x24)
                rows.erase(reader.u16());
            if (opcode == 0x23)
                for (int count = reader.u16(); count > 0; --count) {
                    auto row = vco::Json::array();
                    for (auto &column : columns)
                        row.push_back(value(reader, column));
                    rows.push_back(row);
                }
            if (opcode == 0x25)
                for (int count = reader.u16(); count > 0; --count) {
                    int row = reader.u16(), column = reader.u8();
                    rows.at(row).at(column) = value(reader, columns.at(column));
                }
            if (reader.position != packet.size())
                throw std::runtime_error("Trailing bytes in native table update");
        }
        player.output.clear();
        return changes;
    }
    void ids(const std::string &name, const std::vector<int> &expected) const {
        std::vector<int> actual;
        for (auto &row : rows(name))
            actual.push_back(row.at(0).get<int>());
        if (actual != expected)
            throw std::runtime_error("Unexpected original row order in " + name + ": " + rows(name).dump());
    }
};
