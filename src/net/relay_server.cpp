#include "net/relay_server.hpp"

#include <algorithm>
#include <random>

namespace snooker::net {

uint64_t RelayServer::secret() { // The system's own source of chance, on Windows and Linux alike
    static std::random_device source;
    return static_cast<uint64_t>(source()) << 32 | source();
}

RelayServer::RelayServer(uint32_t ip, uint16_t port, const RelayRooms::Limits& limits)
    : listener_(Socket::listen(ip, port)),
      rooms_({.send = [this](int who, const Bytes& m) {
                  const auto c = callers_.find(who);
                  if (c != callers_.end()) c->second.pipe.send(m);
              },
              .hangUp = [this](int who) {
                  const auto c = callers_.find(who);
                  if (c != callers_.end() && c->second.closing < 0.0) c->second.closing = kLastWords;
              },
              .random = &secret},
             limits) {}

void RelayServer::update(double dt) {
    if (!running()) return;
    Address from{};
    for (int i = 0; i < 64; ++i) {
        Socket s = listener_.accept(from);
        if (!s.valid()) break;
        const auto near = std::count_if(callers_.begin(), callers_.end(), [&](const auto& c) { return c.second.ip == from.ip; });
        if (callers() >= kMostCallers || near >= kMostFromOnePlace) continue; // Hangs up
        const int id = nextId_++;
        callers_[id] = Caller{Pipe(std::move(s), true), from.ip, -1.0};
        rooms_.arrived(id, from.ipText());
    }
    std::vector<int> ids;
    for (const auto& c : callers_) ids.push_back(c.first);
    Bytes m;
    for (const int id : ids) {
        Caller& c = callers_[id];
        c.pipe.pump();
        while (c.closing < 0.0 && c.pipe.receive(m)) rooms_.said(id, m);
    }
    rooms_.update(dt);
    for (const int id : ids) {
        Caller& c = callers_[id];
        if (c.pipe.unsent()) c.pipe.pump();
        if (c.closing >= 0.0) {
            c.closing -= dt;
            if (c.pipe.unsent() && !c.pipe.dead() && c.closing > 0.0) continue;
        } else if (!c.pipe.dead()) {
            continue;
        } else {
            rooms_.left(id);
        }
        callers_.erase(id);
    }
}

void RelayServer::wait(int ms) const {
    std::vector<Socket::Handle> reading{listener_.handle()}, writing;
    for (const auto& [id, c] : callers_) {
        reading.push_back(c.pipe.socket().handle());
        if (c.pipe.unsent()) writing.push_back(c.pipe.socket().handle());
    }
    waitForAny(reading, writing, ms);
}

} // namespace snooker::net
