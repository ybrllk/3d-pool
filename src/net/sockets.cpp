#include "net/sockets.hpp"

#include "net/line.hpp"

#include <algorithm>
#include <array>
#include <cstring>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <winsock2.h>
#include <ws2tcpip.h>
#else
#include <arpa/inet.h>
#include <cerrno>
#include <fcntl.h>
#include <netdb.h>
#include <netinet/in.h>
#include <netinet/tcp.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>
#endif

namespace snooker::net {

namespace {

constexpr std::size_t kMostUnsent = 1024 * 1024; // Whoever does not read this much is gone
constexpr std::size_t kLongest = kMaxMessage + 1;

#ifdef _WIN32
using Length = int;
using Native = SOCKET;
struct Winsock { // Windows wants to be asked first
    Winsock() { WSADATA d; WSAStartup(MAKEWORD(2, 2), &d); }
    ~Winsock() { WSACleanup(); }
};
void wake() { static const Winsock once; }
bool mustWait() { const int e = WSAGetLastError(); return e == WSAEWOULDBLOCK || e == WSAEINPROGRESS; }
void neverWait(Native s) { u_long on = 1; ioctlsocket(s, FIONBIO, &on); }
constexpr int kFlags = 0;
#else
using Length = socklen_t;
using Native = int;
void wake() {}
bool mustWait() { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINPROGRESS || errno == EINTR; }
void neverWait(Native s) { fcntl(s, F_SETFL, fcntl(s, F_GETFL, 0) | O_NONBLOCK); }
#ifdef MSG_NOSIGNAL
constexpr int kFlags = MSG_NOSIGNAL;
#else
constexpr int kFlags = 0;
#endif
#endif

Native native(Socket::Handle h) { return static_cast<Native>(h); }

sockaddr_in at(uint32_t ip, uint16_t port) {
    sockaddr_in a{};
    a.sin_family = AF_INET;
    a.sin_addr.s_addr = htonl(ip);
    a.sin_port = htons(port);
    return a;
}

void turnOn(Native s, int level, int what) {
    const int on = 1;
    setsockopt(s, level, what, reinterpret_cast<const char*>(&on), sizeof on);
}

Socket made(int type) {
    wake();
    const auto s = ::socket(AF_INET, type, 0);
    Socket out(static_cast<Socket::Handle>(s));
    if (out.valid()) neverWait(s);
    if (out.valid() && type == SOCK_STREAM) turnOn(s, IPPROTO_TCP, TCP_NODELAY); // Small messages, at once
    return out;
}

} // namespace

std::string Address::ipText() const {
    return std::to_string(ip >> 24) + "." + std::to_string((ip >> 16) & 255) + "." + std::to_string((ip >> 8) & 255) + "." +
           std::to_string(ip & 255);
}

std::optional<Address> lookUp(const std::string& host, uint16_t port) {
    wake();
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_STREAM;
    if (getaddrinfo(host.c_str(), nullptr, &want, &found) != 0 || found == nullptr) return std::nullopt;
    sockaddr_in a{};
    std::memcpy(&a, found->ai_addr, sizeof a);
    freeaddrinfo(found);
    return Address{ntohl(a.sin_addr.s_addr), port};
}

std::vector<uint32_t> ownAddresses() {
    wake();
    std::vector<uint32_t> out;
    std::array<char, 256> name{};
    if (gethostname(name.data(), static_cast<Length>(name.size() - 1)) != 0) return out;
    addrinfo want{}, *found = nullptr;
    want.ai_family = AF_INET;
    want.ai_socktype = SOCK_DGRAM;
    if (getaddrinfo(name.data(), nullptr, &want, &found) != 0) return out;
    for (const addrinfo* i = found; i != nullptr; i = i->ai_next) {
        sockaddr_in a{};
        std::memcpy(&a, i->ai_addr, sizeof a);
        const uint32_t ip = ntohl(a.sin_addr.s_addr);
        if ((ip >> 24) != 127 && std::find(out.begin(), out.end(), ip) == out.end()) out.push_back(ip);
    }
    freeaddrinfo(found);
    return out;
}

void Socket::close() {
    if (h_ == kNone) return;
#ifdef _WIN32
    closesocket(native(h_));
#else
    ::close(h_);
#endif
    h_ = kNone;
}

Socket Socket::listen(uint32_t ip, uint16_t port) {
    Socket s = made(SOCK_STREAM);
    if (!s.valid()) return s;
#ifdef _WIN32
    turnOn(native(s.h_), SOL_SOCKET, SO_EXCLUSIVEADDRUSE);
#else
    turnOn(s.h_, SOL_SOCKET, SO_REUSEADDR); // A restarted relay must not wait for the old lines to expire
#endif
    const sockaddr_in a = at(ip, port);
    if (::bind(native(s.h_), reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 || ::listen(native(s.h_), 64) != 0) s.close();
    return s;
}

Socket Socket::connect(const Address& to) {
    Socket s = made(SOCK_STREAM);
    if (!s.valid()) return s;
    const sockaddr_in a = at(to.ip, to.port);
    if (::connect(native(s.h_), reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0 && !mustWait()) s.close();
    return s;
}

Socket Socket::udp(uint32_t ip, uint16_t port) {
    Socket s = made(SOCK_DGRAM);
    if (!s.valid()) return s;
    turnOn(native(s.h_), SOL_SOCKET, SO_BROADCAST);
    const sockaddr_in a = at(ip, port);
    if (::bind(native(s.h_), reinterpret_cast<const sockaddr*>(&a), sizeof a) != 0) s.close();
    return s;
}

uint16_t Socket::port() const {
    sockaddr_in a{};
    Length n = sizeof a;
    return valid() && getsockname(native(h_), reinterpret_cast<sockaddr*>(&a), &n) == 0 ? ntohs(a.sin_port) : uint16_t{0};
}

Socket Socket::accept(Address& from) {
    sockaddr_in a{};
    Length n = sizeof a;
    const auto s = ::accept(native(h_), reinterpret_cast<sockaddr*>(&a), &n);
    Socket out(static_cast<Handle>(s));
    if (!out.valid()) return out;
    neverWait(s);
    turnOn(s, IPPROTO_TCP, TCP_NODELAY);
    from = {ntohl(a.sin_addr.s_addr), ntohs(a.sin_port)};
    return out;
}

Socket::Ready Socket::ready() const {
    if (!valid()) return Ready::Failed;
#ifdef _WIN32
    WSAPOLLFD p{native(h_), POLLOUT, 0};
    const int n = WSAPoll(&p, 1, 0);
#else
    pollfd p{h_, POLLOUT, 0};
    const int n = ::poll(&p, 1, 0);
#endif
    if (n == 0) return Ready::NotYet;
    int error = 0;
    Length size = sizeof error;
    getsockopt(native(h_), SOL_SOCKET, SO_ERROR, reinterpret_cast<char*>(&error), &size);
    return n < 0 || error != 0 || (p.revents & (POLLERR | POLLHUP)) ? Ready::Failed : Ready::Yes;
}

int Socket::write(const uint8_t* data, std::size_t n) {
    const auto sent = ::send(native(h_), reinterpret_cast<const char*>(data), static_cast<Length>(n), kFlags);
    return sent >= 0 ? static_cast<int>(sent) : mustWait() ? 0 : -1;
}

int Socket::read(uint8_t* data, std::size_t n) {
    const auto got = ::recv(native(h_), reinterpret_cast<char*>(data), static_cast<Length>(n), 0);
    return got > 0 ? static_cast<int>(got) : got < 0 && mustWait() ? 0 : -1;
}

void Socket::writeTo(const Address& to, const Bytes& packet) {
    const sockaddr_in a = at(to.ip, to.port);
    ::sendto(native(h_), reinterpret_cast<const char*>(packet.data()), static_cast<Length>(packet.size()), kFlags,
             reinterpret_cast<const sockaddr*>(&a), sizeof a);
}

bool Socket::readFrom(Address& from, Bytes& packet) {
    std::array<uint8_t, 512> buffer{};
    sockaddr_in a{};
    Length n = sizeof a;
    const auto got = ::recvfrom(native(h_), reinterpret_cast<char*>(buffer.data()), static_cast<Length>(buffer.size()), 0,
                                reinterpret_cast<sockaddr*>(&a), &n);
    if (got <= 0) return false;
    packet.assign(buffer.begin(), buffer.begin() + got);
    from = {ntohl(a.sin_addr.s_addr), ntohs(a.sin_port)};
    return true;
}

void waitForAny(const std::vector<Socket::Handle>& reading, const std::vector<Socket::Handle>& writing, int ms) {
#ifdef _WIN32
    std::vector<WSAPOLLFD> all;
#else
    std::vector<pollfd> all;
#endif
    for (const auto h : reading) all.push_back({native(h), POLLIN, 0});
    for (const auto h : writing) all.push_back({native(h), POLLOUT, 0});
#ifdef _WIN32
    WSAPoll(all.data(), static_cast<ULONG>(all.size()), ms);
#else
    ::poll(all.data(), static_cast<nfds_t>(all.size()), ms);
#endif
}

void Pipe::send(const Bytes& message) {
    if (dead_ || message.empty() || message.size() > kLongest) return;
    if (out_.size() - outAt_ > kMostUnsent) { dead_ = true; return; }
    out_.push_back(static_cast<uint8_t>(message.size()));
    out_.push_back(static_cast<uint8_t>(message.size() >> 8));
    out_.insert(out_.end(), message.begin(), message.end());
}

void Pipe::pump() {
    if (dead()) return;
    if (!open_) {
        const auto r = socket_.ready();
        if (r == Socket::Ready::Failed) dead_ = true;
        if (r != Socket::Ready::Yes) return;
        open_ = true;
    }
    while (unsent()) {
        const int n = socket_.write(out_.data() + outAt_, out_.size() - outAt_);
        if (n < 0) dead_ = true;
        if (n <= 0) break;
        outAt_ += static_cast<std::size_t>(n);
    }
    if (!unsent()) out_.clear(), outAt_ = 0;
    else if (outAt_ > 65536) out_.erase(out_.begin(), out_.begin() + static_cast<std::ptrdiff_t>(outAt_)), outAt_ = 0;
    if (inAt_ > 0) in_.erase(in_.begin(), in_.begin() + static_cast<std::ptrdiff_t>(inAt_)), inAt_ = 0;
    std::array<uint8_t, 16384> buffer{};
    while (!dead_ && in_.size() < 8 * kLongest) { // The rest waits in the system
        const int n = socket_.read(buffer.data(), buffer.size());
        if (n < 0) dead_ = true; // What came before is still handed out
        if (n <= 0) break;
        in_.insert(in_.end(), buffer.begin(), buffer.begin() + n);
    }
}

bool Pipe::receive(Bytes& message) {
    if (in_.size() - inAt_ < 2) return false;
    const std::size_t n = in_[inAt_] | static_cast<std::size_t>(in_[inAt_ + 1]) << 8;
    if (n == 0 || n > kLongest) { dead_ = true; in_.clear(); inAt_ = 0; return false; }
    if (in_.size() - inAt_ < 2 + n) return false;
    const auto from = in_.begin() + static_cast<std::ptrdiff_t>(inAt_ + 2);
    message.assign(from, from + static_cast<std::ptrdiff_t>(n));
    inAt_ += 2 + n;
    return true;
}

} // namespace snooker::net
