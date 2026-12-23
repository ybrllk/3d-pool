#pragma once

#include "net/bytes.hpp"

namespace snooker::net {

inline constexpr std::size_t kMaxMessage = 16 * 1024;

// A way for two games to pass messages: a room on a relay today, Steam later. It arrives whole and in
// order or not at all, and while the friend is away it is lost. A line that breaks mends itself.
class Line {
public:
    enum class Trouble : uint8_t {
        None,
        NoServer,   // It can not be reached
        NoRoom,     // No room with that code
        RoomFull,
        Refused,    // The server is full, or does not know this version
        RoomClosed, // It was there and is gone
    };
    virtual ~Line() = default;
    virtual void update(double dt) = 0;
    virtual bool online() const = 0;     // This side is connected
    virtual bool friendHere() const = 0; // Both are
    virtual void send(const Bytes& message) = 0;
    virtual bool receive(Bytes& message) = 0;
    virtual Trouble trouble() const = 0; // Anything but None is final
};

} // namespace snooker::net
