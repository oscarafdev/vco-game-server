#pragma once
#include <chrono>
#include <map>
#include <string>
namespace vco::social {
// A transport handoff moves a live social session without leaving its team or guild.
// Tickets are opaque, short-lived, and valid once against the current source owner.
class SessionHandoffs {
  public:
    using Time = std::chrono::steady_clock::time_point;
    std::string prepare(const std::string &session, const std::string &owner,
                        Time now = std::chrono::steady_clock::now());
    bool accept(const std::string &session, const std::string &ticket, const std::string &current_owner,
                Time now = std::chrono::steady_clock::now());
    bool pending(const std::string &session, const std::string &owner,
                 Time now = std::chrono::steady_clock::now());
    void cancel(const std::string &session, const std::string &owner);

  private:
    struct Ticket {
        std::string owner, value;
        Time expires;
    };
    std::map<std::string, Ticket> tickets_;
};
} // namespace vco::social
