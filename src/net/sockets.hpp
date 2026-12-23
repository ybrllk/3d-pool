#pragma once

#include "net/bytes.hpp"

#include <cstdint>
#include <optional>
#include <string>
#include <utility>
#include <vector>

namespace snooker::net {

// An IPv4 address and port, as numbers
struct Address {
    uint32_t ip = 0;
    uint16_t port = 0;
    std::string ipText() const;
};
inline constexpr uint32_t kThisPc = 0x7F000001U;

// Asks for the number behind a name. May take seconds: not for the thread that draws.
std::optional<Address> lookUp(const std::string& host, uint16_t port);
std::vector<uint32_t> ownAddresses(); // Of this PC on its networks, as far as it knows them

// One socket that never waits
class Socket {
public:
#ifdef _WIN32
    using Handle = uintptr_t;
#else
    using Handle = int;
#endif
    static constexpr Handle kNone = static_cast<Handle>(-1);

    Socket() = default;
    explicit Socket(Handle h) : h_(h) {}
    Socket(Socket&& o) noexcept : h_(std::exchange(o.h_, kNone)) {}
    Socket& operator=(Socket&& o) noexcept {
        if (this != &o) close(), h_ = std::exchange(o.h_, kNone);
        return *this;
    }
    ~Socket() { close(); }

    static Socket listen(uint32_t ip, uint16_t port); // Port 0: any free one
    static Socket connect(const Address& to);         // Under way: see `ready`
    static Socket udp(uint32_t ip, uint16_t port);    // May broadcast

    bool valid() const { return h_ != kNone; }
    Handle handle() const { return h_; }
    void close();
    uint16_t port() const;
    Socket accept(Address& from);
    enum class Ready : uint8_t { NotYet, Yes, Failed };
    Ready ready() const; // After connect

    // Bytes moved; 0 if it would have to wait, -1 if the line is dead
    int write(const uint8_t* data, std::size_t n);
    int read(uint8_t* data, std::size_t n);
    void writeTo(const Address& to, const Bytes& packet);
    bool readFrom(Address& from, Bytes& packet);

private:
    Handle h_ = kNone;
};

// Waits until one of them has news, or `ms` have passed. For the relay program only.
void waitForAny(const std::vector<Socket::Handle>& reading, const std::vector<Socket::Handle>& writing, int ms);

// Whole messages over a TCP line, each with its length in front
class Pipe {
public:
    Pipe() = default;
    explicit Pipe(Socket s, bool connected) : socket_(std::move(s)), open_(connected) {}

    void pump(); // Moves what can be moved
    void send(const Bytes& message);
    bool receive(Bytes& message);
    bool open() const { return open_ && !dead_; }
    bool dead() const { return dead_ || !socket_.valid(); }
    bool unsent() const { return outAt_ < out_.size(); }
    const Socket& socket() const { return socket_; }

private:
    Socket socket_;
    bool open_ = false, dead_ = false;
    Bytes in_, out_;
    std::size_t inAt_ = 0, outAt_ = 0;
};

} // namespace snooker::net
