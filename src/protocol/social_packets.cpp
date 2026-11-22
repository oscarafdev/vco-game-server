#include "vco/protocol/packets.hpp"
namespace vco::protocol {
namespace {
std::string ui_command(const std::string &text) {
    auto cleaned = ui_line(text);
    cleaned.erase(std::remove(cleaned.begin(), cleaned.end(), '%'), cleaned.end());
    return trim_text(cleaned);
}
} // namespace
Bytes channel_chat(int channel, const std::string &sender, const std::string &title,
                   const std::string &text) {
    std::string command = "c ";
    command += std::to_string(channel);
    command += ' ';
    command += ui_token(sender);
    command += ' ';
    command += ui_token(title);
    command += ' ';
    command += ui_line(text);
    return script(command);
}
Bytes whisper_echo(const std::string &receiver, const std::string &text) {
    std::string command = "c 0 ";
    command += ui_token(receiver);
    command += ' ';
    command += ui_line(text);
    return script(command);
}
Bytes player_info(const std::string &name, int photo, const std::string &rank, const std::string &level,
                  const std::string &country) {
    std::string command = "UpdatePlayerInfo ";
    command += ui_token(name);
    command += ' ';
    command += std::to_string(photo);
    for (auto &field : {rank, level, country}) {
        command += ' ';
        command += ui_token(field);
    }
    return script(command);
}
Bytes question_box(const std::string &text, const std::string &yes, const std::string &no) {
    std::string command = "ShowQBox ";
    command += ui_line(text);
    command += '\b';
    command += ui_command(yes);
    command += '\b';
    command += ui_command(no);
    return script(command);
}
} // namespace vco::protocol
