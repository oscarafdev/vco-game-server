#pragma once
#include "vco/game/data.hpp"
struct TemporaryFile {
    std::filesystem::path path;
    explicit TemporaryFile(const std::string &suffix)
        : path(std::filesystem::temp_directory_path() / ("vco-fixture-" + vco::game::uuid() + suffix)) {}
    TemporaryFile(const TemporaryFile &) = delete;
    TemporaryFile &operator=(const TemporaryFile &) = delete;
    ~TemporaryFile() {
        std::error_code ignored;
        std::filesystem::remove(path, ignored);
    }
    void write(const vco::Bytes &bytes) const {
        std::ofstream output(path, std::ios::binary | std::ios::trunc);
        output.write(reinterpret_cast<const char *>(bytes.data()), bytes.size());
        if (!output)
            throw std::runtime_error("Cannot write private temporary fixture");
    }
};
