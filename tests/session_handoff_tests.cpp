#include "vco/social/session_handoffs.hpp"
#include <stdexcept>
namespace {
void check(bool value, const char *reason) {
    if (!value)
        throw std::runtime_error(reason);
}
} // namespace
void session_handoff_tests() {
    using namespace vco::social;
    SessionHandoffs tickets;
    auto now = std::chrono::steady_clock::now();
    check(tickets.prepare("", "zone-a", now).empty() && tickets.prepare("player", "", now).empty(),
          "Session handoffs require an existing session and owner identity");
    auto ticket = tickets.prepare("player", "zone-a", now);
    check(!ticket.empty() && tickets.prepare("player", "zone-a", now) == ticket,
          "Lost prepare reply can retry the same ticket without extending its lifetime");
    check(tickets.prepare("player", "zone-b", now).empty() &&
              !tickets.accept("player", "wrong", "zone-a", now) &&
              !tickets.accept("player", ticket, "zone-b", now),
          "Another owner or forged ticket cannot take a pending social session");
    tickets.cancel("player", "zone-b");
    check(tickets.pending("player", "zone-a", now), "Another owner cannot cancel an in-flight handoff");
    check(tickets.accept("player", ticket, "zone-a", now) && !tickets.accept("player", ticket, "zone-a", now),
          "Valid social handoff ticket is consumed exactly once");
    ticket = tickets.prepare("player", "zone-b", now);
    tickets.cancel("player", "zone-b");
    check(!tickets.accept("player", ticket, "zone-b", now),
          "Explicit source abort invalidates its handoff ticket");
    ticket = tickets.prepare("player", "zone-b", now);
    auto later = now + std::chrono::seconds(15);
    check(!tickets.accept("player", ticket, "zone-b", later) && !tickets.pending("player", "zone-b", later),
          "Handoff lifetime ends at the expiry boundary without an anonymous ticket leak");
    auto renewed = tickets.prepare("player", "zone-b", later);
    check(!renewed.empty() && renewed != ticket,
          "Expired transition receives a distinct ticket and cannot accept its predecessor");
}
