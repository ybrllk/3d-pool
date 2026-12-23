#pragma once

#include "net/relay_rooms.hpp"
#include "net/sockets.hpp"

#include <map>
#include <memory>

namespace snooker::net {

// RelayRooms behind a port. The pool-relay program runs one for the internet; a game that makes a room
// runs its own for the friends on the same network.
class RelayServer {
public:
    RelayServer(uint32_t ip, uint16_t port, const RelayRooms::Limits& limits = RelayRooms::Limits{});

    bool running() const { return listener_.valid(); }
    uint16_t port() const { return listener_.port(); }
    void update(double dt);
    void wait(int ms) const; // Until somebody wants something
    const RelayRooms& rooms() const { return rooms_; }
    int callers() const { return static_cast<int>(callers_.size()); }

private:
    struct Caller {
        Pipe pipe;
        uint32_t ip = 0;
        double closing = -1.0; // Time left to take the last words
    };
    static constexpr int kMostCallers = 2000, kMostFromOnePlace = 24;
    static uint64_t secret();
    static constexpr double kLastWords = 2.0;

    Socket listener_;
    std::map<int, Caller> callers_;
    int nextId_ = 1;
    RelayRooms rooms_;
};

} // namespace snooker::net
