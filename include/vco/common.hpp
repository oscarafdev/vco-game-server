#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
namespace vco {
using Json = nlohmann::ordered_json;
using Bytes = std::vector<std::uint8_t>;
inline Json read_json(const std::filesystem::path &path) {
    std::ifstream input(path);
    if (!input)
        throw std::runtime_error("Cannot read " + path.string());
    return Json::parse(input, nullptr, true, true);
}
inline void log(const std::string &role, const std::string &message) {
    std::cout << role << " " << message << std::endl;
}
inline Bytes bytes(const Json &value) {
    if (value.is_binary())
        return value.get_binary();
    return value.get<Bytes>();
}
} // namespace vco
