#include "vco/protocol/packets.hpp"
#include "vco/protocol/password.hpp"
#include "vco/security/password_verifier.hpp"
#include "vco/storage/repository.hpp"
#include <algorithm>
#include <openssl/crypto.h>
#include <termios.h>
#include <unistd.h>
namespace {
class HiddenInput {
    termios original_{};
    bool active_ = false;

  public:
    HiddenInput() {
        if (!isatty(STDIN_FILENO))
            return;
        if (tcgetattr(STDIN_FILENO, &original_) != 0)
            throw std::runtime_error("Cannot inspect terminal input");
        auto hidden = original_;
        hidden.c_lflag &= ~ECHO;
        if (tcsetattr(STDIN_FILENO, TCSAFLUSH, &hidden) != 0)
            throw std::runtime_error("Cannot hide password input");
        active_ = true;
    }
    ~HiddenInput() {
        if (active_)
            tcsetattr(STDIN_FILENO, TCSAFLUSH, &original_);
    }
    HiddenInput(const HiddenInput &) = delete;
    HiddenInput &operator=(const HiddenInput &) = delete;
};
struct SecretString {
    std::string value;
    ~SecretString() {
        OPENSSL_cleanse(value.data(), value.size());
    }
    SecretString() = default;
    SecretString(const SecretString &) = delete;
    SecretString &operator=(const SecretString &) = delete;
};
std::string password_line() {
    std::string value;
    if (!std::getline(std::cin, value))
        throw std::runtime_error("Password input required on stdin");
    if (!value.empty() && value.back() == '\r')
        value.pop_back();
    return value;
}
} // namespace
int main(int argc, char **argv) {
    try {
        std::string config = "config/server.json", operation, name;
        for (int i = 1; i < argc; ++i) {
            const std::string argument = argv[i];
            if (argument == "--config" && i + 1 < argc)
                config = argv[++i];
            else if ((argument == "create" || argument == "reset") && i + 1 < argc && operation.empty()) {
                operation = argument;
                name = vco::protocol::normalize_identity(argv[++i]);
            } else
                throw std::invalid_argument("Usage: vco-account [--config path] create|reset account");
        }
        if (operation.empty() || name.empty())
            throw std::invalid_argument("A valid account name and create/reset operation are required");
        const auto settings = vco::read_json(config);
        SecretString password;
        {
            HiddenInput hidden;
            if (isatty(STDIN_FILENO))
                std::cerr << "Password: " << std::flush;
            password.value = password_line();
            if (isatty(STDIN_FILENO)) {
                std::cerr << "\nConfirm password: " << std::flush;
                SecretString confirmation;
                confirmation.value = password_line();
                const bool equal = password.value == confirmation.value;
                if (!equal)
                    throw std::invalid_argument("Passwords do not match");
                std::cerr << '\n';
            }
        }
        if (password.value.empty() || password.value.size() > 31 ||
            !std::all_of(password.value.begin(), password.value.end(),
                         [](unsigned char c) { return c >= 32 && c < 127; }))
            throw std::invalid_argument("Use 1..31 printable ASCII password characters for the beta client");
        auto digest = vco::protocol::password_digest(password.value);
        OPENSSL_cleanse(password.value.data(), password.value.size());
        auto verifier = vco::security::make_password_verifier(digest);
        OPENSSL_cleanse(digest.data(), digest.size());
        vco::storage::Repository repository(settings.at("DatabasePath").get<std::string>());
        repository.register_credential("login:" + name, verifier, operation == "reset");
        std::cout << "Credentials " << (operation == "reset" ? "reset" : "registered") << " for " << name
                  << ". Character data unchanged.\n";
        return 0;
    } catch (const std::exception &error) {
        std::cerr << error.what() << '\n';
        return 1;
    }
}
