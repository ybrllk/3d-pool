#pragma once

#include "net/bytes.hpp"
#include "net/line.hpp"

#include <array>
#include <functional>
#include <map>
#include <string>
#include <vector>

namespace snooker::net {

// What a game and a relay say to each other; the friend's messages travel inside Data.
enum class Relay : uint8_t {
    // From the game
    Create, // version
    Join,   // version, code
    Rejoin, // version, code, key: after a lost line, to the same seat
    Data,   // message
    Leave,
    Alive,  // And the relay says it back
    // From the relay
    Room,   // code, key, whether the friend is there
    Friend, // whether they are there now
    Refused, // Line::Trouble
    Last = Refused
};
inline constexpr int kRelayVersion = 1;

// Six letters and digits that can not be mistaken for each other, read out or written down
inline constexpr std::size_t kCodeLength = 6;
inline constexpr char kCodeLetters[] = "ABCDEFGHJKMNPQRSTUVWXYZ23456789";
std::string tidyCode(const std::string& typed); // Capitals, without spaces and dashes, "" if it can not be one

// The rooms of a relay: brings two players together by a code and passes on what they say, unread and
// unkept. Knows no sockets; relay_server.hpp gives it those. Everything a caller sends is suspect.
class RelayRooms {
public:
    struct Limits {
        int rooms = 500;
        int triesPerMinute = 12;        // Joining, for each address: the codes can not be guessed
        int roomsPerMinute = 6;         // Made, for each address
        double keepSeat = 150.0;        // For a player whose line broke
        double silence = 20.0;          // Without a word: the line counts as broken
        double greeting = 8.0;          // To say what they want
        double bytesPerSecond = 32.0 * 1024.0, burst = 512.0 * 1024.0;
    };
    using Caller = int;
    struct Out {
        std::function<void(Caller, const Bytes&)> send;
        std::function<void(Caller)> hangUp; // After what was sent; `left` is not called for it
        std::function<uint64_t()> random;   // Nobody may be able to guess it
    };

    explicit RelayRooms(Out out) : RelayRooms(std::move(out), Limits{}) {}
    RelayRooms(Out out, const Limits& limits) : out_(std::move(out)), limits_(limits) {}

    void update(double dt);
    void arrived(Caller who, const std::string& address);
    void said(Caller who, const Bytes& message);
    void left(Caller who);

    int rooms() const { return static_cast<int>(rooms_.size()); }
    bool full(const std::string& code) const;
    bool open(const std::string& code) const; // There, with a seat for a friend

private:
    struct Seat {
        Caller who = -1;
        uint64_t key = 0; // 0: nobody has it
        double goneFor = 0.0;
    };
    struct Room { std::array<Seat, 2> seats; };
    struct Guest {
        std::string address, code;
        int seat = 0;
        double quietFor = 0.0, credit = 0.0;
    };
    struct Visits { double joins = 0.0, rooms = 0.0; };

    void refuse(Caller who, Line::Trouble why);
    void seat(Caller who, const std::string& code, int seat);
    void leaveRoom(Caller who, bool forGood);
    void tell(Caller who, Relay type, const Bytes& body = {});
    void hangUp(Caller who);

    Out out_;
    Limits limits_;
    std::map<std::string, Room> rooms_;
    std::map<Caller, Guest> guests_;
    std::map<std::string, Visits> visits_;
};

} // namespace snooker::net
