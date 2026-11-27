#pragma once
#include "vco/protocol/codec.hpp"
#include "vco/protocol/client_profile.hpp"
#include <unordered_map>
namespace vco::protocol {
class Packets {
    Json definitions_;
    Json tables_;
    std::unordered_map<std::string, std::size_t> indices_;

  public:
    explicit Packets(const std::filesystem::path &data, ClientVariant variant = ClientVariant::VcoBeta);
    Json known(const Json &properties) const;
    bool accepts(const std::string &name, const Json &value) const;
    void value(Writer &writer, const std::string &type, const Json &value) const;
    void values(Writer &writer, const Json &properties) const;
    Bytes property_definitions() const;
    Bytes properties(int object, const Json &properties, bool own = false) const;
    Bytes table_create(const std::string &name) const;
    Bytes table_rows(const std::string &name, const Json &rows) const;
    Bytes table_cell(const std::string &name, int row, int column, const Json &value) const;
    Bytes table_clear(const std::string &name) const;
    Bytes view_item(int view, int index, const Json &properties, bool update = false) const;
    Bytes view_properties(int view, const Json &properties) const;
    const Json &tables() const {
        return tables_;
    }
    bool has(const std::string &name) const {
        return indices_.contains(name);
    }
};
Bytes handshake();
Bytes verify_picture();
Bytes server_list(const Json &config);
Bytes character_list(const Json &characters, const Json &catalog, const Json &creation,
                     ClientVariant variant = ClientVariant::VcoBeta);
Bytes create_info(const Json &creation);
Bytes script(const std::string &text, int object = 0, int second = 0);
Bytes system_message(const std::string &text, int kind = 2);
Bytes dialogue(int object, const Json &entries);
std::string ui_line(const std::string &text);
std::string ui_token(const std::string &text);
std::string trim_text(const std::string &text);
bool equal_text(const std::string &a, const std::string &b);
bool latin1_name(const std::string &text, std::size_t maximum);
std::string truncate_latin1(const std::string &text, std::size_t maximum);
Bytes channel_chat(int channel, const std::string &sender, const std::string &title, const std::string &text);
Bytes whisper_echo(const std::string &receiver, const std::string &text);
Bytes player_info(const std::string &name, int photo, const std::string &rank, const std::string &level,
                  const std::string &country);
Bytes question_box(const std::string &text, const std::string &yes, const std::string &no);
Bytes broadside(int ship, int target, int side, int shell, int balls, float x, float z, float scatter,
                float speed, int seed);
Bytes volley(int victim, int shell, int balls, float fraction, float x, float z, const std::string &text,
             std::uint32_t color = 0xff0000);
Bytes play_action(int object, int action, bool attack = false);
Bytes floating_text(int object, const std::string &text, std::uint32_t color, const std::string &effect = "",
                    float x = 0, float y = 0, float z = 0);
Bytes place(int object, float x, float y, float z, float dx, float dz, float speed = 0, int heading = 0,
            int destination_heading = 0, int turn = 0, int action = 0);
Bytes move(int object, float x, float z, float speed, int heading = 0, int turn = 0, int action = 0);
std::string decode_identity(std::span<const std::uint8_t> packet);
std::string normalize_identity(const std::string &name);
std::string decode_legacy_identity(const std::string &key);
Bytes encode_identity(const std::string &name);
} // namespace vco::protocol
