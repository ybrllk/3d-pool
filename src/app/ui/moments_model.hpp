#pragma once

// The words and figures of a match's big moments and its result, Raylib/ImGui-free for the unit tests.

#include "app/moments/match_stats.hpp"
#include "app/moments/records.hpp"
#include "app/store/pay.hpp"

#include <string>
#include <vector>

namespace snooker::ui {

// "" for None.
std::string momentTitle(moments::RackMoment m);
// Snooker, as it happens: "You: a break of 50".
std::string breakMarkLine(const std::string& who, int mark);

// One line of the result: a figure for each player, the better one marked.
struct StatRow {
    std::string label;
    std::string left, right;
    int better = -1; // 0 or 1, -1 when neither is
};
std::vector<StatRow> statRows(GameRulesetType mode, const moments::PlayerStats& a, const moments::PlayerStats& b);

// "New record: 9 balls in a row", "" when nothing was beaten.
std::string recordNewsLine(const moments::RecordNews& news, const moments::Records& records);
// What the rack just finished paid in Chalk, and the match so far once it is over; "" when neither did.
std::string chalkLine(const store::RackPay& rack, int match, bool matchOver);
// The pause drawer's list: label and figure.
std::vector<StatRow> recordRows(const moments::Records& records);

// The sign on the score bar.
struct MatchPoint {
    bool player[2] = {false, false};
    bool both() const { return player[0] && player[1]; }
};
MatchPoint matchPoint(const MatchController& match);
// For both at once: "Deciding rack".
std::string decidingLine(GameRulesetType mode);

} // namespace snooker::ui
