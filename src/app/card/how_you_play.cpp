#include "app/card/how_you_play.hpp"

#include "app/text/strings.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace snooker::card {

void ShotLog::add(const Shot& shot) {
    if (size_ < kShotsKept) ++size_;
    else first_ = (first_ + 1) % kShotsKept;
    shots_[slot(size_ - 1)] = shot;
}

void ShotLog::settle(Shot::Next next) {
    if (pending()) shots_[slot(size_ - 1)].next = next;
}

bool ShotLog::operator==(const ShotLog& o) const {
    if (size_ != o.size_) return false;
    for (int i = 0; i < size_; ++i)
        if (!(at(i) == o.at(i))) return false;
    return true;
}

std::array<Score, kSides> howYouPlay(const ShotLog& log) {
    std::array<int, kSides> sum{}, count{};
    const auto book = [&](Side side, int value) {
        sum[static_cast<std::size_t>(side)] += value;
        ++count[static_cast<std::size_t>(side)];
    };
    for (int i = 0; i < log.size(); ++i) {
        const Shot& s = log.at(i);
        if (s.breakShot) {
            book(Side::Break, s.made ? std::min(100, 50 * s.balls) : 0);
            continue;
        }
        const int made = s.made ? 100 : 0;
        if (s.tried) book(Side::Potting, made);
        if (s.tried && s.far) book(Side::Long, made);
        if (s.tried && s.matchPoint) book(Side::Nerve, made);
        if (s.next != Shot::Next::Potted && s.next != Shot::Next::Missed) continue;
        if (s.made) book(Side::Position, s.next == Shot::Next::Potted ? 100 : 0);
        else book(Side::Safety, s.next == Shot::Next::Missed ? 100 : 0);
    }
    std::array<Score, kSides> out{};
    for (std::size_t i = 0; i < out.size(); ++i)
        if (count[i] > 0) out[i] = {(2 * sum[i] + count[i]) / (2 * count[i]), count[i]};
    return out;
}

const char* sideName(Side side) {
    using text::tr;
    switch (side) {
        case Side::Potting: return tr("Potting");
        case Side::Long: return tr("Long shots");
        case Side::Break: return tr("side|Break");
        case Side::Position: return tr("Position");
        case Side::Safety: return tr("Safety");
        case Side::Nerve: return tr("Nerve");
    }
    return "";
}

Reading readShot(const TableGeometry& table, Vec2 white, Vec2 ball, Vec2 direction) {
    double best = -1.0, away = 0.0;
    for (const PocketZone& p : table.pockets()) {
        const Vec2 to = p.mouthCenter - ball;
        const double d = to.length();
        const double cosine = d > 1e-6 ? to.dot(direction) / d : 1.0;
        if (cosine > best) best = cosine, away = d;
    }
    return {best >= std::cos(kOffLine * std::numbers::pi / 180.0), (ball - white).length() + away > kFar};
}

} // namespace snooker::card
