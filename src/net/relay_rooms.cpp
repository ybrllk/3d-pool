#include "net/relay_rooms.hpp"

#include <algorithm>
#include <vector>

namespace snooker::net {

std::string tidyCode(const std::string& typed) {
    std::string out;
    for (const char raw : typed) {
        const char c = raw >= 'a' && raw <= 'z' ? static_cast<char>(raw - 'a' + 'A') : raw;
        if (c == ' ' || c == '-') continue;
        if (c == '\0' || std::string(kCodeLetters).find(c) == std::string::npos) return {};
        out += c;
    }
    return out.size() == kCodeLength ? out : std::string{};
}

bool RelayRooms::full(const std::string& code) const {
    const auto r = rooms_.find(code);
    return r != rooms_.end() && r->second.seats[1].key != 0;
}

bool RelayRooms::open(const std::string& code) const { return rooms_.count(code) > 0 && !full(code); }

void RelayRooms::tell(Caller who, Relay type, const Bytes& body) {
    Bytes m{static_cast<uint8_t>(type)};
    m.insert(m.end(), body.begin(), body.end());
    out_.send(who, m);
}

void RelayRooms::hangUp(Caller who) {
    guests_.erase(who);
    out_.hangUp(who);
}

void RelayRooms::refuse(Caller who, Line::Trouble why) {
    tell(who, Relay::Refused, {static_cast<uint8_t>(why)});
    hangUp(who);
}

void RelayRooms::arrived(Caller who, const std::string& address) {
    Guest g{};
    g.address = address;
    g.credit = limits_.burst;
    guests_[who] = g;
}

void RelayRooms::seat(Caller who, const std::string& code, int n) {
    Room& room = rooms_[code];
    Seat& mine = room.seats[static_cast<std::size_t>(n)];
    const Seat& theirs = room.seats[static_cast<std::size_t>(1 - n)];
    if (mine.who >= 0 && mine.who != who) hangUp(mine.who); // The old line had not noticed yet
    mine.who = who;
    mine.goneFor = 0.0;
    while (mine.key == 0) mine.key = out_.random();
    guests_[who].code = code;
    guests_[who].seat = n;
    Writer w;
    w.text(code, kCodeLength), w.bits(mine.key), w.flag(theirs.who >= 0);
    tell(who, Relay::Room, w.out);
    if (theirs.who >= 0) tell(theirs.who, Relay::Friend, {1});
}

void RelayRooms::leaveRoom(Caller who, bool forGood) {
    const auto g = guests_.find(who);
    if (g == guests_.end() || g->second.code.empty()) return;
    const auto r = rooms_.find(g->second.code);
    const int n = g->second.seat;
    g->second.code.clear();
    if (r == rooms_.end()) return;
    Seat& mine = r->second.seats[static_cast<std::size_t>(n)];
    const Caller friendly = r->second.seats[static_cast<std::size_t>(1 - n)].who;
    mine.who = -1;
    if (friendly >= 0) tell(friendly, Relay::Friend, {0});
    if (!forGood) return;
    mine = Seat{};
    if (n == 0 || friendly < 0) { // The room is its maker's
        if (friendly >= 0) {
            guests_[friendly].code.clear();
            refuse(friendly, Line::Trouble::RoomClosed);
        }
        rooms_.erase(r);
    }
}

void RelayRooms::left(Caller who) {
    leaveRoom(who, false);
    guests_.erase(who);
}

void RelayRooms::update(double dt) {
    std::vector<Caller> silent;
    for (auto& [who, g] : guests_) {
        g.quietFor += dt;
        g.credit = std::min(limits_.burst, g.credit + dt * limits_.bytesPerSecond);
        if (g.quietFor > (g.code.empty() ? limits_.greeting : limits_.silence)) silent.push_back(who);
    }
    for (const Caller who : silent) {
        leaveRoom(who, false);
        hangUp(who);
    }
    std::vector<std::string> over;
    for (auto& [code, room] : rooms_) {
        bool anyone = false;
        for (Seat& s : room.seats) {
            if (s.who >= 0) anyone = true;
            else if (s.key != 0 && (s.goneFor += dt) > limits_.keepSeat) s = Seat{};
            anyone = anyone || s.key != 0;
        }
        if (!anyone || room.seats[0].key == 0) over.push_back(code);
    }
    for (const auto& code : over) {
        const Caller friendly = rooms_[code].seats[1].who;
        rooms_.erase(code);
        if (friendly >= 0) {
            guests_[friendly].code.clear();
            refuse(friendly, Line::Trouble::RoomClosed);
        }
    }
    for (auto v = visits_.begin(); v != visits_.end();) {
        v->second.joins -= dt * limits_.triesPerMinute / 60.0;
        v->second.rooms -= dt * limits_.roomsPerMinute / 60.0;
        v->second.joins = std::max(0.0, v->second.joins), v->second.rooms = std::max(0.0, v->second.rooms);
        v = v->second.joins + v->second.rooms <= 0.0 ? visits_.erase(v) : std::next(v);
    }
}

void RelayRooms::said(Caller who, const Bytes& m) {
    const auto it = guests_.find(who);
    if (it == guests_.end()) return;
    Guest& g = it->second;
    g.credit -= static_cast<double>(m.size()) + 16.0;
    const bool known = !g.code.empty();
    if (m.empty() || m.size() > kMaxMessage + 1 || g.credit < 0.0 || m[0] > static_cast<uint8_t>(Relay::Alive)) {
        leaveRoom(who, false);
        return hangUp(who);
    }
    const Relay type = static_cast<Relay>(m[0]);
    if (type == Relay::Alive || type == Relay::Data) {
        if (!known) return;
        g.quietFor = 0.0;
        if (type == Relay::Alive) return tell(who, Relay::Alive);
        const Caller friendly = rooms_[g.code].seats[static_cast<std::size_t>(1 - g.seat)].who;
        if (friendly >= 0) out_.send(friendly, m);
        return;
    }
    if (type == Relay::Leave) {
        leaveRoom(who, true);
        return hangUp(who);
    }
    if (known) return; // One room at a time
    Reader r(std::span<const uint8_t>{m}.subspan(1));
    int version = 0;
    r.whole(version, 0, 1 << 20);
    if (!r.ok() || version != kRelayVersion) return refuse(who, Line::Trouble::Refused);
    Visits& v = visits_[g.address];
    if (type == Relay::Create) {
        if (++v.rooms > limits_.roomsPerMinute || rooms() >= limits_.rooms) return refuse(who, Line::Trouble::Refused);
        std::string code;
        do {
            code.clear();
            uint64_t n = out_.random();
            for (std::size_t i = 0; i < kCodeLength; ++i, n /= sizeof(kCodeLetters) - 1) code += kCodeLetters[n % (sizeof(kCodeLetters) - 1)];
        } while (rooms_.count(code) > 0);
        return seat(who, code, 0);
    }
    if (++v.joins > limits_.triesPerMinute) return refuse(who, Line::Trouble::Refused);
    std::string code;
    r.text(code, kCodeLength);
    const auto room = rooms_.find(code);
    if (type == Relay::Join) {
        if (!r.done() || room == rooms_.end()) return refuse(who, Line::Trouble::NoRoom);
        if (full(code)) return refuse(who, Line::Trouble::RoomFull);
        return seat(who, code, 1);
    }
    uint64_t key = 0;
    r.bits(key);
    if (r.done() && key != 0 && room != rooms_.end())
        for (int n = 0; n < 2; ++n)
            if (room->second.seats[static_cast<std::size_t>(n)].key == key) {
                --v.joins; // No guess
                return seat(who, code, n);
            }
    refuse(who, Line::Trouble::RoomClosed);
}

} // namespace snooker::net
