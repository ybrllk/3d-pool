// Rooms: two games finding each other by a code, on one network or through the relay.
#include <catch2/catch_test_macros.hpp>

#include "core/match_action.hpp"
#include "net/friend_match.hpp"
#include "net/room_line.hpp"

#include <chrono>
#include <map>
#include <random>
#include <thread>

using namespace snooker;
using namespace snooker::net;

namespace {

// RelayRooms with callers that are only numbers
struct Desk {
    std::map<int, std::vector<Bytes>> got;
    std::vector<int> hungUp;
    uint64_t chance = 1;
    RelayRooms rooms;

    explicit Desk(const RelayRooms::Limits& l = RelayRooms::Limits{})
        : rooms({.send = [this](int who, const Bytes& m) { got[who].push_back(m); },
                 .hangUp = [this](int who) { hungUp.push_back(who); },
                 .random = [this] { return chance = chance * 6364136223846793005ULL + 1442695040888963407ULL; }},
                l) {}

    static Bytes ask(Relay type, const std::string& code = "", uint64_t key = 0, int version = kRelayVersion) {
        Writer w;
        w.whole(version, 0, 0);
        if (type != Relay::Create) w.text(code, 20);
        if (type == Relay::Rejoin) w.bits(key);
        Bytes m{static_cast<uint8_t>(type)};
        m.insert(m.end(), w.out.begin(), w.out.end());
        return m;
    }
    struct Seat { std::string code; uint64_t key = 0; bool there = false; };
    Seat come(int who, const Bytes& m, const std::string& from = "10.0.0.1") {
        got[who].clear();
        rooms.arrived(who, from);
        rooms.said(who, m);
        Seat s;
        for (const Bytes& b : got[who])
            if (b[0] == static_cast<uint8_t>(Relay::Room)) {
                Reader r(std::span<const uint8_t>{b}.subspan(1));
                r.text(s.code, 20), r.bits(s.key), r.flag(s.there);
            }
        return s;
    }
    Line::Trouble refusal(int who) {
        for (const Bytes& b : got[who])
            if (b[0] == static_cast<uint8_t>(Relay::Refused)) return static_cast<Line::Trouble>(b[1]);
        return Line::Trouble::None;
    }
    bool gone(int who) const { return std::count(hungUp.begin(), hungUp.end(), who) > 0; }
};

Bytes data(const std::string& text) {
    Bytes m{static_cast<uint8_t>(Relay::Data)};
    m.insert(m.end(), text.begin(), text.end());
    return m;
}

// Runs `step` with the real time that passes until `done`
template <class S, class D> bool within(double seconds, S&& step, D&& done) {
    using Clock = std::chrono::steady_clock;
    const auto start = Clock::now();
    auto last = start;
    while (!done()) {
        const auto now = Clock::now();
        if (std::chrono::duration<double>(now - start).count() > seconds) return false;
        step(std::chrono::duration<double>(now - last).count());
        last = now;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return true;
}

// Stands between a game and the relay, so that the line can be cut
struct Cable {
    explicit Cable(uint16_t relay) : door(Socket::listen(kThisPc, 0)), to(relay) {}
    Socket door;
    uint16_t to;
    bool cut = false;
    struct Wire { Socket a, b; bool up = false; };
    std::vector<Wire> lines;
    void update() {
        Address from{};
        for (Socket s = door.accept(from); s.valid(); s = door.accept(from))
            if (!cut) lines.push_back({std::move(s), Socket::connect({kThisPc, to})});
        if (cut) lines.clear();
        for (auto& [a, b, up] : lines) {
            uint8_t buffer[4096];
            // Asked only while it connects, as the game does: Windows calls a line failed as soon as the
            // other end has hung up, with its last words still to be read
            if (!up && !(up = b.ready() == Socket::Ready::Yes)) continue;
            if (const int n = a.read(buffer, sizeof buffer); n > 0) b.write(buffer, static_cast<std::size_t>(n));
            if (const int n = b.read(buffer, sizeof buffer); n > 0) a.write(buffer, static_cast<std::size_t>(n));
        }
    }
};

} // namespace

TEST_CASE("Rooms: codes are read kindly", "[rooms]") {
    CHECK(tidyCode("abc-234") == "ABC234");
    CHECK(tidyCode(" KX 7M 2P ") == "KX7M2P");
    CHECK(tidyCode("ABC23").empty());
    CHECK(tidyCode("ABC2345").empty());
    CHECK(tidyCode("ABC10O").empty()); // Letters that are never used
    CHECK(tidyCode("小明").empty());
    CHECK(tidyCode("").empty());
}

TEST_CASE("Rooms: a server's name", "[rooms]") {
    CHECK(parseServer("play.example.org")->port == kRelayPort);
    CHECK(parseServer("10.0.0.5:99")->port == 99);
    CHECK(parseServer("10.0.0.5:99")->host == "10.0.0.5");
    for (const char* bad : {"", ":99", "a b", "x:", "x:0", "x:70000", "x:9a", "x:99999999999999", "x/y"}) CHECK_FALSE(parseServer(bad));
}

TEST_CASE("Rooms: two players meet by a code and nobody else hears them", "[rooms]") {
    Desk d;
    const auto a = d.come(1, Desk::ask(Relay::Create));
    REQUIRE(tidyCode(a.code) == a.code);
    CHECK_FALSE(a.there);
    CHECK(d.rooms.open(a.code));
    const auto x = d.come(9, Desk::ask(Relay::Create)); // Another room
    CHECK(x.code != a.code);
    const auto b = d.come(2, Desk::ask(Relay::Join, a.code));
    CHECK(b.code == a.code);
    CHECK(b.there);
    CHECK(b.key != a.key);
    CHECK(d.rooms.full(a.code));
    CHECK(d.got[1].back() == Bytes{static_cast<uint8_t>(Relay::Friend), 1});
    d.rooms.said(1, data("hello"));
    CHECK(d.got[2].back() == data("hello"));
    d.rooms.said(2, data("you"));
    CHECK(d.got[1].back() == data("you"));
    CHECK(d.got[9].size() == 1);
    d.come(3, Desk::ask(Relay::Join, a.code));
    CHECK(d.refusal(3) == Line::Trouble::RoomFull);
    CHECK(d.gone(3));
    d.come(4, Desk::ask(Relay::Join, "ZZZZZZ"));
    CHECK(d.refusal(4) == Line::Trouble::NoRoom);
    d.come(5, Desk::ask(Relay::Create, "", 0, kRelayVersion + 1));
    CHECK(d.refusal(5) == Line::Trouble::Refused);
}

TEST_CASE("Rooms: a broken line gets its seat back, and only with its key", "[rooms]") {
    Desk d;
    const auto a = d.come(1, Desk::ask(Relay::Create));
    const auto b = d.come(2, Desk::ask(Relay::Join, a.code));
    d.rooms.left(2);
    CHECK(d.got[1].back() == Bytes{static_cast<uint8_t>(Relay::Friend), 0});
    d.come(3, Desk::ask(Relay::Join, a.code)); // The seat is kept
    CHECK(d.refusal(3) == Line::Trouble::RoomFull);
    d.come(4, Desk::ask(Relay::Rejoin, a.code, b.key + 1));
    CHECK(d.refusal(4) == Line::Trouble::RoomClosed);
    const auto again = d.come(5, Desk::ask(Relay::Rejoin, a.code, b.key));
    CHECK(again.key == b.key);
    CHECK(again.there);
    CHECK(d.got[1].back() == Bytes{static_cast<uint8_t>(Relay::Friend), 1});
    // The relay may not have noticed that the old line is dead
    const auto once = d.come(6, Desk::ask(Relay::Rejoin, a.code, a.key));
    CHECK(once.key == a.key);
    CHECK(d.gone(1));
    d.rooms.said(5, data("still there?"));
    CHECK(d.got[6].back() == data("still there?"));
}

TEST_CASE("Rooms: they close, and seats come free", "[rooms]") {
    Desk d;
    const auto a = d.come(1, Desk::ask(Relay::Create));
    d.come(2, Desk::ask(Relay::Join, a.code));
    d.rooms.said(2, {static_cast<uint8_t>(Relay::Leave)});
    CHECK(d.rooms.open(a.code)); // For somebody else
    d.come(3, Desk::ask(Relay::Join, a.code));
    CHECK(d.rooms.full(a.code));
    d.rooms.said(1, {static_cast<uint8_t>(Relay::Leave)}); // Its maker goes
    CHECK(d.refusal(3) == Line::Trouble::RoomClosed);
    CHECK(d.rooms.rooms() == 0);

    const auto c = d.come(4, Desk::ask(Relay::Create));
    d.come(5, Desk::ask(Relay::Join, c.code));
    d.rooms.left(4);
    for (int i = 0; i < 149; ++i) d.rooms.update(1.0), d.rooms.said(5, {static_cast<uint8_t>(Relay::Alive)});
    CHECK(d.rooms.rooms() == 1);
    d.rooms.update(2.0);
    CHECK(d.rooms.rooms() == 0);
    CHECK(d.refusal(5) == Line::Trouble::RoomClosed);
}

TEST_CASE("Rooms: nobody can guess, flood or fill the relay", "[rooms]") {
    RelayRooms::Limits l{};
    l.rooms = 5;
    Desk d(l);
    int id = 100;
    int refused = 0;
    for (int i = 0; i < 40; ++i) { // Guessing codes
        d.come(++id, Desk::ask(Relay::Join, "ABCDEF"), "6.6.6.6");
        refused += d.refusal(id) == Line::Trouble::Refused;
    }
    CHECK(refused == 28);
    d.come(++id, Desk::ask(Relay::Join, "ABCDEF"), "7.7.7.7"); // Others are not held up
    CHECK(d.refusal(id) == Line::Trouble::NoRoom);
    for (int i = 0; i < 10; ++i) d.come(++id, Desk::ask(Relay::Create), "8.8.8." + std::to_string(i));
    CHECK(d.rooms.rooms() == 5);

    Desk e;
    const auto a = e.come(1, Desk::ask(Relay::Create));
    e.come(2, Desk::ask(Relay::Join, a.code));
    for (int i = 0; i < 200 && !e.gone(2); ++i) e.rooms.said(2, data(std::string(8000, 'x')));
    CHECK(e.gone(2)); // Talks without end
    e.rooms.arrived(3, "1.1.1.1");
    for (int i = 0; i < 9; ++i) e.rooms.update(1.0);
    CHECK(e.gone(3)); // Says nothing
    CHECK_FALSE(e.gone(1));
    for (int i = 0; i < 12; ++i) e.rooms.update(1.0);
    CHECK(e.gone(1));
    e.come(4, data("no room yet"));
    e.rooms.said(4, Bytes{});
    CHECK(e.gone(4));
    e.come(5, {200, 1, 2, 3});
    CHECK(e.gone(5));
    std::minstd_rand dice(3);
    for (int i = 0; i < 5000; ++i) { // Anything at all
        Bytes m(dice() % 24);
        for (auto& b : m) b = static_cast<uint8_t>(dice() % 9);
        e.rooms.arrived(1000 + i % 7, "2.2.2." + std::to_string(i % 200));
        e.rooms.said(1000 + i % 7, m);
        if (i % 3 == 0) e.rooms.left(1000 + i % 5);
        e.rooms.update(0.5);
    }
}

TEST_CASE("Rooms: over real sockets, with a cut cable", "[rooms][sockets]") {
    RelayServer relay(kThisPc, 0);
    REQUIRE(relay.running());
    Cable cable(relay.port());
    RoomLine a(Address{kThisPc, relay.port()}, "");
    std::unique_ptr<RoomLine> b;
    const auto step = [&](double dt) {
        a.update(dt);
        if (b) b->update(dt);
        cable.update();
        relay.update(dt);
    };
    REQUIRE(within(5.0, step, [&] { return a.inRoom(); }));
    b = std::make_unique<RoomLine>(Address{kThisPc, cable.door.port()}, a.code());
    REQUIRE(within(5.0, step, [&] { return a.friendHere() && b->friendHere(); }));
    const Bytes large(kMaxMessage, 7);
    Bytes got;
    b->send(large), b->send({1, 2, 3});
    REQUIRE(within(5.0, step, [&] { return a.receive(got); }));
    CHECK(got == large);
    REQUIRE(within(5.0, step, [&] { return a.receive(got); }));
    CHECK(got == Bytes{1, 2, 3});
    cable.cut = true;
    REQUIRE(within(5.0, step, [&] { return !a.friendHere() && !b->online(); }));
    CHECK(b->trouble() == Line::Trouble::None);
    cable.cut = false;
    REQUIRE(within(8.0, step, [&] { return a.friendHere() && b->friendHere(); }));
    a.send({5});
    REQUIRE(within(5.0, step, [&] { return b->receive(got); }));
    CHECK(got == Bytes{5});
    a.leave();
    REQUIRE(within(5.0, step, [&] { return b->trouble() == Line::Trouble::RoomClosed; }));
}

TEST_CASE("Rooms: no such room, and no such server", "[rooms][sockets]") {
    RelayServer relay(kThisPc, 0);
    RoomLine a(Address{kThisPc, relay.port()}, "ABCDEF");
    REQUIRE(within(5.0, [&](double dt) { a.update(dt), relay.update(dt); }, [&] { return a.trouble() != Line::Trouble::None; }));
    CHECK(a.trouble() == Line::Trouble::NoRoom);
    const uint16_t nobody = [] { return Socket::listen(kThisPc, 0).port(); }();
    RoomLine b(Address{kThisPc, nobody}, "");
    REQUIRE(within(10.0, [&](double dt) { b.update(dt); }, [&] { return b.trouble() != Line::Trouble::None; }));
    CHECK(b.trouble() == Line::Trouble::NoServer);
}

TEST_CASE("Rooms: a match between two games that find each other", "[rooms][sockets][online]") {
    // Once on their own network, once through a relay
    for (const bool through : {false, true}) {
        CAPTURE(through);
        RelayServer relay(kThisPc, 0);
        const auto server = through ? std::optional(ServerName{"127.0.0.1", relay.port()}) : std::nullopt;
        MatchConfig c{};
        c.shotClockEnabled = true;
        auto hostLine = std::make_unique<HostLine>(server);
        HostLine* hl = hostLine.get();
        MatchController m[2];
        std::unique_ptr<FriendMatch> s[2];
        s[0] = FriendMatch::host(std::move(hostLine), "Ada", c);
        const auto step = [&](double dt) {
            for (int i = 0; i < 2; ++i)
                if (s[i]) s[i]->update(dt, m[i]);
            relay.update(dt);
        };
        REQUIRE(within(6.0, step, [&] { return !hl->code().empty(); }));
        CHECK(hl->internet() == through);
        const std::string code = hl->code();
        CHECK(relay.rooms().open(code) == through);
        std::unique_ptr<Line> guestLine;
        if (through) guestLine = std::make_unique<RoomLine>(*server, code); // As from another network
        else guestLine = std::make_unique<GuestLine>(code, std::nullopt);
        s[1] = FriendMatch::guest(std::move(guestLine), "Bo");
        REQUIRE(within(8.0, step, [&] { return s[0]->stage() == FriendMatch::Stage::Room && s[1]->stage() == FriendMatch::Stage::Room; }));
        s[0]->setReady(true), s[1]->setReady(true);
        REQUIRE(within(5.0, step, [&] { return s[0]->matchesStarted() == 1 && s[1]->matchesStarted() == 1; }));
        const int who = playerToAct(m[0]);
        REQUIRE(s[who]->act(m[who], MatchAction::place(m[who].geometry().findValidCueBallSpot(true, false, m[who].table()))));
        ShotInput shot{};
        shot.cueSpeed = 4.0;
        shot.elevationDeg = m[who].geometry().computeMinCueElevationDeg(m[who].table(), 0.0);
        REQUIRE(s[who]->act(m[who], MatchAction::play(shot)));
        REQUIRE(within(20.0, step, [&] {
            return m[0].phase() != TurnPhase::Simulating && m[1].phase() != TurnPhase::Simulating && m[1].lastShot().cueSpeed == 4.0 &&
                   (s[0]->myTurn(m[0]) || s[1]->myTurn(m[1])) && pack(m[0].snapshot()) == pack(m[1].snapshot());
        }));
        CHECK(s[0]->corrections() + s[1]->corrections() == 0);
        s[0].reset(); // The host closes the game
        REQUIRE(within(5.0, step, [&] { return s[1]->end() != FriendMatch::End::None; }));
    }
}
