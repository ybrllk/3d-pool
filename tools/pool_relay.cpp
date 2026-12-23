// pool-relay: the server behind the room codes. Joins two games by a code and passes on what they say;
// keeps nothing, and tells neither the other's address. See docs/RELAY.md.
#include "net/room_line.hpp"

#include <chrono>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <string>

namespace {
volatile std::sig_atomic_t stop = 0;
void onSignal(int) { stop = 1; }
} // namespace

int main(int argc, char** argv) {
    using namespace snooker::net;
    const auto server = parseServer("0.0.0.0" + (argc > 1 ? ":" + std::string(argv[1]) : std::string{}));
    if (argc > 2 || !server) {
        std::fprintf(stderr, "usage: pool-relay [port]   (%d if none is given)\n", kRelayPort);
        return 2;
    }
    RelayServer relay(0, server->port);
    if (!relay.running()) {
        std::fprintf(stderr, "pool-relay: port %d can not be used\n", server->port);
        return 1;
    }
    std::signal(SIGINT, onSignal);
    std::signal(SIGTERM, onSignal);
    std::printf("pool-relay: listening on port %d\n", relay.port());
    std::fflush(stdout);
    using Clock = std::chrono::steady_clock;
    auto last = Clock::now();
    double untilReport = 0.0;
    int rooms = -1;
    while (stop == 0) {
        relay.wait(100);
        const auto now = Clock::now();
        const double dt = std::chrono::duration<double>(now - last).count();
        last = now;
        relay.update(dt);
        if ((untilReport -= dt) <= 0.0 && rooms != relay.rooms().rooms()) { // Numbers only: who plays is nobody's business
            rooms = relay.rooms().rooms();
            untilReport = 60.0;
            std::printf("rooms %d, players %d\n", rooms, relay.callers());
            std::fflush(stdout);
        }
    }
    std::printf("pool-relay: stopped\n");
    return 0;
}
