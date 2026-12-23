#include "app/ui/positions_model.hpp"

#include "app/text/names.hpp"
#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::ui {

using text::tr;
using text::trf;

int ballsLeft(const TableState& t) {
    return static_cast<int>(std::count_if(t.balls.begin(), t.balls.end(), [](const BallState& b) { return b.id != kCueBallId && b.inTable && !b.pocketed; }));
}

std::string positionGame(const moments::Position& p) { return text::modeName(p.table.ruleset); }

std::string positionBalls(const moments::Position& p) {
    const int n = ballsLeft(p.at.table);
    return n == 1 ? std::string(tr("1 ball left")) : trf("{0} balls left", {std::to_string(n)});
}

std::string positionsHelp(bool canKeep, bool practice, bool matchWaits) {
    std::string s = canKeep    ? tr("An empty place keeps the balls as they lie now. A picture puts them back, to practise.")
                    : practice ? tr("A picture puts the balls back, to practise. To save a position, break or move some balls first.")
                               : tr("A picture puts the balls back, to practise. To save a position, break first and let the balls stop.");
    if (matchWaits) s += std::string("\n") + tr("Your match waits on the home screen.");
    return s;
}

} // namespace snooker::ui
