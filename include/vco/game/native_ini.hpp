#pragma once
#include "vco/common.hpp"

namespace vco::game {
struct NativeIniSection {
    std::string name;
    std::vector<std::pair<std::string, std::string>> entries;
};
struct NativeIniOptions {
    bool legacy_text = false;
    bool inline_comments = true;
};
// Preserves section/entry order and duplicate keys. Missing optional files are empty.
std::vector<NativeIniSection> read_native_ini(const std::filesystem::path &path,
                                              NativeIniOptions options = {});
} // namespace vco::game
