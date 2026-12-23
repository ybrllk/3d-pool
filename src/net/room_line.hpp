#pragma once

#include "net/line.hpp"
#include "net/relay_server.hpp"
#include "net/sockets.hpp"

#include <deque>
#include <future>
#include <memory>
#include <optional>
#include <string>

namespace snooker::net {

inline constexpr uint16_t kRelayPort = 47808;

// A relay by name: "example.org" or "example.org:1234". Nothing if it is neither.
struct ServerName {
    std::string host;
    uint16_t port = kRelayPort;
};
std::optional<ServerName> parseServer(const std::string& text);

// A seat in a relay's room. If the line breaks it calls again, and gets the same seat.
class RoomLine : public Line {
public:
    // code: the room to join, or "" to make one
    RoomLine(const Address& relay, const std::string& code);
    RoomLine(const ServerName& relay, const std::string& code); // Looks the name up on the side
    ~RoomLine() override;

    void update(double dt) override;
    bool online() const override { return seated_; }
    bool friendHere() const override { return seated_ && friend_; }
    void send(const Bytes& message) override;
    bool receive(Bytes& message) override;
    Trouble trouble() const override { return trouble_; }
    const std::string& code() const { return code_; } // Once there is a room
    bool inRoom() const { return key_ != 0; }
    void leave(); // For good: the friend is told

private:
    void call();
    void heard(const Bytes& message);
    void say(Relay type, const Bytes& body = {});

    std::future<std::optional<Address>> lookUp_;
    std::optional<Address> relay_;
    std::string code_;
    uint64_t key_ = 0;
    std::optional<Pipe> pipe_;
    bool greeted_ = false, seated_ = false, friend_ = false;
    Trouble trouble_ = Trouble::None;
    double now_ = 0.0, calledAt_ = 0.0, heardAt_ = 0.0, saidAt_ = 0.0, waitUntil_ = 0.0;
    std::deque<Bytes> in_;
};

// How PCs on one network find a room: the one that wants to join asks everybody for its code, and only
// the one that has it answers, with where to call.
inline constexpr uint16_t kFindPorts[] = {47809, 47810, 47811, 47812}; // Several, for several games on one PC
class RoomBeacon {
public:
    RoomBeacon();
    void update(const std::string& shownCode, const std::string& code, uint16_t port); // Answers those who ask

private:
    Socket socket_;
};
class RoomSearch {
public:
    explicit RoomSearch(std::string code);
    struct Found { Address relay; std::string code; };
    std::optional<Found> update(double dt); // Asks now and then

private:
    std::string code_;
    std::vector<Socket> sockets_;
    double next_ = 0.0;
};

// The line of the player who makes the room. It is open on this network and, with a relay on the
// internet, there too, under one code; the first way a friend comes by is the one that stays.
class HostLine : public Line {
public:
    explicit HostLine(const std::optional<ServerName>& relay);
    ~HostLine() override;

    void update(double dt) override;
    bool online() const override;
    bool friendHere() const override;
    void send(const Bytes& message) override;
    bool receive(Bytes& message) override;
    Trouble trouble() const override;
    std::string code() const; // To pass on to the friend; "" until there is one
    bool internet() const { return far_ && far_->trouble() == Trouble::None && far_->inRoom(); } // Not only on this network

private:
    std::unique_ptr<RelayServer> server_;
    std::unique_ptr<RoomLine> near_, far_;
    RoomBeacon beacon_;
    RoomLine* chosen_ = nullptr;
    double age_ = 0.0;
};

// The line of the player who has a code: looks on this network first, then asks the relay.
class GuestLine : public Line {
public:
    GuestLine(const std::string& code, const std::optional<ServerName>& relay);
    ~GuestLine() override;

    void update(double dt) override;
    bool online() const override { return room_ && room_->online(); }
    bool friendHere() const override { return room_ && room_->friendHere(); }
    void send(const Bytes& message) override { if (room_) room_->send(message); }
    bool receive(Bytes& message) override { return room_ && room_->receive(message); }
    Trouble trouble() const override;

private:
    static constexpr double kSearch = 1.5, kSearchAlone = 4.0; // Without a relay there is only this network
    std::string code_;
    std::optional<ServerName> relay_;
    std::optional<RoomSearch> search_;
    std::unique_ptr<RoomLine> room_;
    double age_ = 0.0;
};

} // namespace snooker::net
