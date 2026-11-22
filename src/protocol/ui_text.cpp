#include "vco/protocol/packets.hpp"
namespace vco::protocol {
std::string trim_text(const std::string &text) {
    auto first = text.find_first_not_of(" \t\r\n\v\f"), last = text.find_last_not_of(" \t\r\n\v\f");
    return first == std::string::npos ? "" : text.substr(first, last - first + 1);
}
bool equal_text(const std::string &a, const std::string &b) {
    if (a.size() != b.size())
        return false;
    auto folded = [](const std::string &text, std::size_t i) {
        auto value = static_cast<unsigned char>(text[i]);
        if (value >= 'A' && value <= 'Z')
            return unsigned(value + 32);
        // Native Latin1 names are stored as UTF-8. Fold À..Þ, excluding the multiplication sign.
        if (i > 0 && static_cast<unsigned char>(text[i - 1]) == 0xc3 && value >= 0x80 && value <= 0x9e &&
            value != 0x97)
            return unsigned(value + 32);
        return unsigned(value);
    };
    for (std::size_t i = 0; i < a.size(); ++i)
        if (folded(a, i) != folded(b, i))
            return false;
    return true;
}
bool latin1_name(const std::string &text, std::size_t maximum) {
    auto encoded = latin1(text);
    return !encoded.empty() && encoded.size() <= maximum &&
           std::none_of(encoded.begin(), encoded.end(), [](unsigned char c) { return c < 32; }) &&
           utf8(std::span(reinterpret_cast<const std::uint8_t *>(encoded.data()), encoded.size())) == text;
}
std::string ui_line(const std::string &text) {
    std::string out;
    for (char c : text)
        if (c != '\r')
            out += c == '\n' || c == '\b' ? ' ' : c;
    return out;
}
std::string truncate_latin1(const std::string &text, std::size_t maximum) {
    auto encoded = latin1(text);
    if (encoded.size() > maximum)
        encoded.resize(maximum);
    return utf8(std::span(reinterpret_cast<const std::uint8_t *>(encoded.data()), encoded.size()));
}
std::string ui_token(const std::string &text) {
    auto out = ui_line(text);
    auto first = out.find_first_not_of(" \t\v\f"), last = out.find_last_not_of(" \t\v\f");
    if (first == std::string::npos)
        return "-";
    out = out.substr(first, last - first + 1);
    for (auto &c : out)
        if (c == ' ' || c == '\t')
            c = '\3';
    return out;
}
} // namespace vco::protocol
