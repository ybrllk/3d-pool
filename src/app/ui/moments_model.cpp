#include "app/ui/moments_model.hpp"

#include "app/text/strings.hpp"

namespace snooker::ui {

using text::tr;
using text::trf;

std::string momentTitle(moments::RackMoment m) {
    switch (m) {
        case moments::RackMoment::None: return "";
        case moments::RackMoment::BreakAndRun: return tr("Break and run");
        case moments::RackMoment::Cleared: return tr("Table cleared");
        case moments::RackMoment::NineOnBreak: return tr("9 on the break");
    }
    return "";
}

std::string breakMarkLine(const std::string& who, int mark) {
    if (mark >= 147) return trf("{0}: maximum break, 147", {who});
    if (mark >= 100) return trf("{0}: a century break", {who});
    return trf("{0}: a break of {1}", {who, std::to_string(mark)});
}

std::vector<StatRow> statRows(GameRulesetType mode, const moments::PlayerStats& a, const moments::PlayerStats& b) {
    std::vector<StatRow> rows;
    const auto count = [&](const char* label, int l, int r, bool lessIsBetter = false) {
        rows.push_back({label, std::to_string(l), std::to_string(r), l == r ? -1 : ((l > r) != lessIsBetter ? 0 : 1)});
    };
    const bool snooker = mode == GameRulesetType::Snooker;
    count(tr("Balls potted"), a.balls, b.balls);
    // Without a shot there is no rate to compare
    const auto rate = [](const moments::PlayerStats& p) { return p.shots > 0 ? std::to_string(p.potPercent()) + "%" : std::string("-"); };
    const bool compare = a.shots > 0 && b.shots > 0 && a.potPercent() != b.potPercent();
    rows.push_back({tr("Pot success"), rate(a), rate(b), compare ? (a.potPercent() > b.potPercent() ? 0 : 1) : -1});
    if (snooker) count(tr("Highest break"), a.highBreak, b.highBreak);
    else count(tr("Best run"), a.bestRun, b.bestRun);
    count(tr("Fouls"), a.fouls, b.fouls, true);
    if (!snooker) {
        const auto breaks = [](const moments::PlayerStats& p) {
            return p.breaks > 0 ? trf("{0} of {1}", {std::to_string(p.breakPots), std::to_string(p.breaks)}) : std::string("-");
        };
        rows.push_back({tr("Breaks with a pot"), breaks(a), breaks(b), -1});
    }
    return rows;
}

std::string recordNewsLine(const moments::RecordNews& news, const moments::Records& r) {
    if (news.highBreak) return trf("New record: a break of {0}", {std::to_string(r.highBreak)});
    if (news.bestRun) return trf("New record: {0} balls in a row", {std::to_string(r.bestRun)});
    return "";
}

std::string chalkLine(const store::RackPay& rack, int match, bool matchOver) {
    const std::string sum = std::to_string(match);
    if (rack.sum() == 0) return matchOver && match > 0 ? trf("{0} Chalk in this match", {sum}) : std::string{};
    std::string line = "+" + trf("{0} Chalk", {std::to_string(rack.sum())});
    const auto add = [&line](const std::string& more) { line += "  ·  " + more; };
    if (matchOver) {
        if (match > rack.sum()) add(trf("{0} in this match", {sum}));
        return line;
    }
    if (rack.clearance > 0) add(trf("{0} for clearing the table", {std::to_string(rack.clearance)}));
    if (rack.bigBreak > 0) add(trf("{0} for the big break", {std::to_string(rack.bigBreak)}));
    return line;
}

std::vector<StatRow> recordRows(const moments::Records& r) {
    const auto row = [](const char* label, std::string value) { return StatRow{label, std::move(value), "", -1}; };
    return {row(tr("Matches won"), trf("{0} of {1}", {std::to_string(r.won), std::to_string(r.played)})),
            row(tr("Best run"), std::to_string(r.bestRun)), row(tr("Highest snooker break"), std::to_string(r.highBreak)),
            row(tr("Racks cleared in one visit"), std::to_string(r.racksCleared))};
}

MatchPoint matchPoint(const MatchController& match) {
    MatchPoint m{};
    for (int p = 0; p < 2; ++p) m.player[p] = match.atMatchPoint(p);
    return m;
}

std::string decidingLine(GameRulesetType mode) {
    return mode == GameRulesetType::Snooker ? tr("Deciding frame") : tr("Deciding rack");
}

} // namespace snooker::ui
