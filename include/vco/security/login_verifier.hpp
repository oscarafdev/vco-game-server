#pragma once
#include "vco/runtime/rpc.hpp"
namespace vco::security {
class LoginVerifier {
    struct State;
    std::shared_ptr<State> state_;

  public:
    LoginVerifier(asio::io_context &io, const Json &config, std::shared_ptr<runtime::RpcClient> storage);
    ~LoginVerifier();
    LoginVerifier(const LoginVerifier &) = delete;
    LoginVerifier &operator=(const LoginVerifier &) = delete;
    void verify(const std::string &account, const Bytes &packet, runtime::Reply reply);
    void shutdown(std::function<void()> complete);
};
} // namespace vco::security
