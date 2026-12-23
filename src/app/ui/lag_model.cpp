#include "app/ui/lag_model.hpp"

#include "app/text/strings.hpp"
#include "core/lag_rules.hpp"

#include <algorithm>
#include <cstdio>

namespace snooker::ui {

using text::tr;
using text::trf;

std::string lagDistance(double gap) {
    if (gap == LagRules::kNotPlayed) return {};
    if (gap < 0.0) return tr("No good");
    char b[16];
    const double cm = gap * 100.0;
    std::snprintf(b, sizeof(b), cm < 9.95 ? "%.1f" : "%.0f", cm);
    return trf("{0} cm", {b});
}

bool coinOnOffer(const RulesState& rules) {
    return rules.phase == TurnPhase::Aiming && rules.reracks == 0 && rules.lagGap[0] == LagRules::kNotPlayed;
}

TrainingCard lagCard(const RulesState& rules, const PlayerNames& names) {
    TrainingCard c{};
    c.lesson = true;
    c.title = tr("Lag for the break");
    if (isFrameEndPhase(rules.phase)) {
        c.counter = trf("{0} wins the lag", {names[static_cast<std::size_t>(std::clamp(rules.frameWinner, 0, 1))]});
        c.text = tr("The winner chooses who breaks.");
        return c;
    }
    const std::size_t player = static_cast<std::size_t>(std::clamp(rules.activePlayer, 0, 1));
    c.counter = trf("{0} to play", {names[player]});
    if (rules.lagGap[0] == LagRules::kNotPlayed) {
        c.text = tr("Pull back about halfway and roll the white off the far cushion and back. The ball that stops nearest the cushion behind you wins. Side cushions are no good.");
        if (coinOnOffer(rules)) c.skip = tr("Toss a coin instead");
    } else if (rules.lagGap[0] < 0.0) {
        c.text = trf("{0}: no good. Any ball that comes off the far cushion once, and no other on the way, wins.", {names[0]});
    } else {
        c.text = trf("{0}: {1} from the cushion. Stop nearer to win.", {names[0], lagDistance(rules.lagGap[0])});
    }
    return c;
}

std::string lagNews(const RulesState& before, const RulesState& now, const PlayerNames& names) {
    if (now.reracks > before.reracks) return tr("Nothing in it. Both play again.");
    if (before.lagGap[0] == LagRules::kNotPlayed && now.lagGap[0] != LagRules::kNotPlayed)
        return names[0] + (text::chinese() ? "：" : ": ") + lagDistance(now.lagGap[0]);
    return {};
}

LagResult lagResult(const RulesState& rules, const PlayerNames& names, bool computerWon, bool computerBreaks) {
    LagResult r{};
    r.winner = std::clamp(rules.frameWinner, 0, 1);
    const std::string& who = names[static_cast<std::size_t>(r.winner)];
    r.headline = trf("{0} wins the lag", {who});
    r.names = names;
    r.distances = {lagDistance(rules.lagGap[0]), lagDistance(rules.lagGap[1])};
    r.chooses = !computerWon;
    r.breaker = r.winner;
    if (computerWon) {
        if (!computerBreaks) r.breaker = 1 - r.winner;
        r.decision = computerBreaks ? trf("{0} chooses to break", {who}) : trf("{0} asks you to break", {who});
    }
    return r;
}

} // namespace snooker::ui
