#include "vco/protocol/packets.hpp"
// Offline fixture encoder; no network access or account creation.
int main(int argc, char **argv) {
    try {
        bool batch = argc == 4 && std::string(argv[1]) == "--batch";
        if (argc != 2 && !batch)
            throw std::runtime_error(
                "Usage: vco-fixture-identity synthetic_account | --batch cppload_prefix count");
        int count = batch ? std::stoi(argv[3]) : 1;
        if (count < 1 || count > 10000 || (batch && !std::string(argv[2]).starts_with("cppload")))
            throw std::invalid_argument("Batch fixtures require a cppload prefix and count 1..10000");
        constexpr char hex[] = "0123456789abcdef";
        for (int i = 0; i < count; ++i) {
            auto account = batch ? std::string(argv[2]) + std::to_string(i) : std::string(argv[1]);
            std::string encoded;
            for (auto byte : vco::protocol::encode_identity(account)) {
                encoded += hex[byte >> 4];
                encoded += hex[byte & 15];
            }
            if (batch)
                std::cout << vco::Json{{"account", account}, {"identity", encoded}}.dump() << '\n';
            else
                std::cout << encoded << '\n';
        }
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
