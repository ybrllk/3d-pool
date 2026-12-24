#include "app/store/pay.hpp"

#include <algorithm>
#include <utility>

namespace snooker::store {

namespace {

void add(Purse& purse, int chalk) { purse.chalk = chalk > kMostChalk - purse.chalk ? kMostChalk : purse.chalk + chalk; }

int lost(const Rack& r) { // Winning pays double
    if (r.online) return 15;
    if (r.match.playMode != PlayMode::VsAI) return 0;
    if (r.ranked) return *r.ranked < rank::Tier::Silver ? 10 : *r.ranked < rank::Tier::Diamond ? 15 : 20; // As good as Easy, Medium and Pro
    if (r.match.aiPersona) return 15;
    switch (r.match.aiDifficulty) {
        case AIDifficulty::Easy: return 10;
        case AIDifficulty::Medium: break;
        case AIDifficulty::Pro: return 20;
    }
    return 15;
}

} // namespace

Rack finishedRack(const MatchController& match, int seat, bool online, bool cleared) {
    const RulesState& r = match.rulesState();
    return {match.config(), online, r.frameWinner == seat, cleared, r.snooker.highestBreak[static_cast<std::size_t>(seat)], 0, false, false,
            r.notice.id == NoticeId::Conceded || r.rackResult == RackResult::Conceded, std::nullopt};
}

RackPay payFor(const Rack& r) {
    const int base = lost(r);
    if (base == 0 || r.givenUp) return {};
    RackPay p{};
    p.rack = base * (r.won ? 2 : 1) * (r.match.ruleset == GameRulesetType::Snooker ? 3 : 1) / (r.shortened ? 2 : 1);
    constexpr int kBall = 5;
    if (!r.won) p.rack = std::min(p.rack, kBall * r.balls);
    else if (r.online && !r.byOwnPot) p.rack = std::min(p.rack, 2 * kBall * r.balls);
    if (r.cleared) p.clearance = 25;
    if (r.highBreak >= 50) p.bigBreak = 50;
    return p;
}

bool bookRack(Purse& purse, uint64_t match, int rack, int chalk) {
    if (chalk <= 0) return false;
    auto& paid = purse.paid;
    auto it = std::find_if(paid.begin(), paid.end(), [&](const PaidRack& p) { return p.match == match; });
    if (it == paid.end()) --it; // The oldest makes room
    else if (rack <= it->rack) return false;
    *it = {match, rack};
    std::rotate(paid.begin(), it, it + 1); // Newest first
    add(purse, chalk);
    return true;
}

OnceOnly bookOnceOnly(Purse& purse, const career::Progress& career, const training::Progress& trained, int storyChapters) {
    const auto fresh = [](int& paid, int now) { return std::max(0, now - std::exchange(paid, std::max(paid, now))); };
    const OnceOnly news{fresh(purse.stars, career.stars()), fresh(purse.lessons, trained.lessonsDone()), fresh(purse.drillStars, trained.stars()), fresh(purse.chapters, storyChapters)};
    add(purse, news.sum());
    return news;
}

} // namespace snooker::store
