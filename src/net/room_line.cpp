#include "net/room_line.hpp"

#include <algorithm>
#include <chrono>

namespace snooker::net {

namespace {

constexpr double kPatience = 8.0;  // For the first answer
constexpr double kAliveEvery = 4.0, kDeadAfter = 14.0, kCallAgain = 2.0;
constexpr char kAsk[] = "LB8K?", kAnswer[] = "LB8K!";

Bytes packet(const char* what, const std::string& code) {
    Bytes b(what, what + 5);
    b.insert(b.end(), code.begin(), code.end());
    return b;
}

bool startsWith(const Bytes& b, const char* what) { return b.size() >= 5 && std::equal(what, what + 5, b.begin()); }

} // namespace

std::optional<ServerName> parseServer(const std::string& text) {
    ServerName s;
    const auto colon = text.find(':');
    s.host = text.substr(0, colon);
    if (s.host.empty() || s.host.size() > 253) return std::nullopt;
    for (const char c : s.host)
        if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '.' || c == '-')) return std::nullopt;
    if (colon == std::string::npos) return s;
    int port = 0;
    for (const char c : text.substr(colon + 1)) {
        if (c < '0' || c > '9' || port > 65535) return std::nullopt;
        port = port * 10 + (c - '0');
    }
    if (port < 1 || port > 65535) return std::nullopt;
    s.port = static_cast<uint16_t>(port);
    return s;
}

// ------------------------------------------------------------------------------------------- a seat
RoomLine::RoomLine(const Address& relay, const std::string& code) : relay_(relay), code_(code) {}

RoomLine::RoomLine(const ServerName& relay, const std::string& code)
    : lookUp_(std::async(std::launch::async, [relay] { return net::lookUp(relay.host, relay.port); })), code_(code) {}

RoomLine::~RoomLine() { leave(); }

void RoomLine::leave() {
    if (pipe_ && pipe_->open() && trouble_ == Trouble::None) {
        say(Relay::Leave);
        pipe_->pump();
    }
    pipe_.reset();
    seated_ = friend_ = false;
    if (trouble_ == Trouble::None) trouble_ = Trouble::RoomClosed;
}

void RoomLine::say(Relay type, const Bytes& body) {
    if (!pipe_) return;
    Bytes m{static_cast<uint8_t>(type)};
    m.insert(m.end(), body.begin(), body.end());
    pipe_->send(m);
    saidAt_ = now_;
}

void RoomLine::send(const Bytes& message) {
    if (friendHere() && message.size() <= kMaxMessage) say(Relay::Data, message);
}

bool RoomLine::receive(Bytes& message) {
    if (in_.empty()) return false;
    message = std::move(in_.front());
    in_.pop_front();
    return true;
}

void RoomLine::call() {
    pipe_.emplace(Socket::connect(*relay_), false);
    greeted_ = false;
    calledAt_ = heardAt_ = now_;
}

void RoomLine::update(double dt) {
    now_ += dt;
    if (trouble_ != Trouble::None) return;
    if (lookUp_.valid()) {
        if (lookUp_.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return;
        relay_ = lookUp_.get();
        if (!relay_) trouble_ = Trouble::NoServer;
        if (!relay_) return;
    }
    if (!pipe_) {
        if (now_ < waitUntil_) return;
        call();
    }
    pipe_->pump();
    if (pipe_->open() && !greeted_) {
        greeted_ = true;
        Writer w;
        w.whole(kRelayVersion, 0, 0);
        if (key_ != 0 || !code_.empty()) w.text(code_, kCodeLength);
        if (key_ != 0) w.bits(key_);
        say(key_ != 0 ? Relay::Rejoin : code_.empty() ? Relay::Create : Relay::Join, w.out);
    }
    Bytes m;
    while (trouble_ == Trouble::None && pipe_->receive(m)) heard(m);
    if (trouble_ != Trouble::None) {
        pipe_.reset();
        seated_ = friend_ = false;
        return;
    }
    if (seated_ && now_ - saidAt_ > kAliveEvery) say(Relay::Alive);
    if (pipe_->unsent()) pipe_->pump();
    const bool silent = now_ - heardAt_ > (seated_ ? kDeadAfter : kPatience);
    if (!pipe_->dead() && !silent) return;
    pipe_.reset();
    seated_ = friend_ = false;
    waitUntil_ = now_ + kCallAgain;
    if (key_ == 0) trouble_ = Trouble::NoServer; // It never worked
}

void RoomLine::heard(const Bytes& m) {
    heardAt_ = now_;
    if (m.empty() || m[0] > static_cast<uint8_t>(Relay::Last)) return;
    Reader r(std::span<const uint8_t>{m}.subspan(1));
    switch (static_cast<Relay>(m[0])) {
        case Relay::Room: {
            std::string code;
            uint64_t key = 0;
            bool there = false;
            r.text(code, kCodeLength), r.bits(key), r.flag(there);
            if (!r.done() || tidyCode(code).empty() || key == 0) return;
            code_ = code, key_ = key;
            seated_ = true;
            friend_ = there;
            return;
        }
        case Relay::Friend: {
            bool there = false;
            r.flag(there);
            if (r.done()) friend_ = there;
            return;
        }
        case Relay::Refused:
            trouble_ = m.size() == 2 && m[1] > 0 && m[1] <= static_cast<uint8_t>(Trouble::RoomClosed) ? static_cast<Trouble>(m[1]) : Trouble::Refused;
            return;
        case Relay::Data:
            if (in_.size() < 4096) in_.emplace_back(m.begin() + 1, m.end());
            return;
        default: return;
    }
}

// ------------------------------------------------------------------------------------------- on one network
RoomBeacon::RoomBeacon() {
    for (const uint16_t port : kFindPorts) {
        socket_ = Socket::udp(0, port);
        if (socket_.valid()) return;
    }
}

void RoomBeacon::update(const std::string& shownCode, const std::string& code, uint16_t port) {
    if (!socket_.valid()) return;
    Address from{};
    Bytes b;
    for (int i = 0; i < 32 && socket_.readFrom(from, b); ++i) {
        if (code.empty() || shownCode.empty() || b != packet(kAsk, shownCode)) continue;
        Bytes answer = packet(kAnswer, shownCode + code);
        answer.push_back(static_cast<uint8_t>(port));
        answer.push_back(static_cast<uint8_t>(port >> 8));
        socket_.writeTo(from, answer);
    }
}

RoomSearch::RoomSearch(std::string code) : code_(std::move(code)) {
    sockets_.push_back(Socket::udp(0, 0));
    for (const uint32_t ip : ownAddresses()) sockets_.push_back(Socket::udp(ip, 0)); // Out by every network it is on
}

std::optional<RoomSearch::Found> RoomSearch::update(double dt) {
    next_ -= dt;
    if (next_ <= 0.0) {
        next_ = 0.35;
        for (auto& s : sockets_) {
            if (!s.valid()) continue;
            for (const uint16_t port : kFindPorts) {
                s.writeTo({0xFFFFFFFFU, port}, packet(kAsk, code_));
                if (&s == &sockets_.front()) s.writeTo({kThisPc, port}, packet(kAsk, code_));
            }
        }
    }
    Address from{};
    Bytes b;
    for (auto& s : sockets_) {
        if (!s.valid()) continue;
        for (int i = 0; i < 32 && s.readFrom(from, b); ++i) {
            if (!startsWith(b, kAnswer) || b.size() != 5 + 2 * kCodeLength + 2) continue;
            const std::string codes(b.begin() + 5, b.begin() + 5 + 2 * kCodeLength);
            const std::string inner = tidyCode(codes.substr(kCodeLength));
            const auto port = static_cast<uint16_t>(b[b.size() - 2] | b[b.size() - 1] << 8);
            if (codes.substr(0, kCodeLength) == code_ && !inner.empty() && port != 0) return Found{{from.ip, port}, inner};
        }
    }
    return std::nullopt;
}

// ------------------------------------------------------------------------------------------- the room's maker
HostLine::HostLine(const std::optional<ServerName>& relay) : server_(std::make_unique<RelayServer>(0U, uint16_t{0})) {
    if (server_->running()) near_ = std::make_unique<RoomLine>(Address{kThisPc, server_->port()}, "");
    if (relay) far_ = std::make_unique<RoomLine>(*relay, "");
}

HostLine::~HostLine() {
    near_.reset();
    server_->update(0.0); // Tells the friend that it has closed
    server_->update(0.0);
}

void HostLine::update(double dt) {
    age_ += dt;
    server_->update(dt);
    if (near_) near_->update(dt);
    if (far_) far_->update(dt);
    if (near_ && server_->running()) server_->update(0.0); // On its way within the same frame
    if (near_ && near_->inRoom() && (!chosen_ || chosen_ == near_.get())) beacon_.update(code(), near_->code(), server_->port());
    if (!chosen_) {
        for (RoomLine* l : {near_.get(), far_.get()})
            if (l != nullptr && !chosen_ && l->friendHere()) chosen_ = l;
        if (chosen_ && far_ && chosen_ != far_.get()) far_->leave();
        if (chosen_ && near_ && chosen_ != near_.get()) near_->leave();
    }
}

std::string HostLine::code() const {
    const auto waits = [](const std::unique_ptr<RoomLine>& l) { return l && !l->inRoom() && l->trouble() == Line::Trouble::None; };
    if (far_ && far_->inRoom()) return far_->code();
    if (waits(far_)) return {};
    return near_ && near_->inRoom() ? near_->code() : std::string{};
}

bool HostLine::online() const { return chosen_ ? chosen_->online() : (near_ && near_->online()) || (far_ && far_->online()); }
bool HostLine::friendHere() const { return chosen_ && chosen_->friendHere(); }
void HostLine::send(const Bytes& message) { if (chosen_) chosen_->send(message); }
bool HostLine::receive(Bytes& message) { return chosen_ && chosen_->receive(message); }

Line::Trouble HostLine::trouble() const {
    if (chosen_) return chosen_->trouble();
    const Trouble a = near_ ? near_->trouble() : Trouble::NoServer, b = far_ ? far_->trouble() : a;
    return a != Trouble::None && b != Trouble::None ? b : Trouble::None;
}

// ------------------------------------------------------------------------------------------- the one with a code
GuestLine::GuestLine(const std::string& code, const std::optional<ServerName>& relay) : code_(tidyCode(code)), relay_(relay) {
    if (!code_.empty()) search_.emplace(code_);
}

GuestLine::~GuestLine() = default;

void GuestLine::update(double dt) {
    age_ += dt;
    if (room_) room_->update(dt);
    if (!search_) return;
    if (const auto found = search_->update(dt)) {
        room_ = std::make_unique<RoomLine>(found->relay, found->code);
        search_.reset();
    } else if (age_ > (relay_ ? kSearch : kSearchAlone)) {
        search_.reset();
        if (relay_) room_ = std::make_unique<RoomLine>(*relay_, code_);
    }
}

Line::Trouble GuestLine::trouble() const {
    if (room_) return room_->trouble();
    return search_ ? Trouble::None : Trouble::NoRoom;
}

} // namespace snooker::net
