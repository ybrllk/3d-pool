#include "app/text/match_text.hpp"

#include "app/text/strings.hpp"

#include <algorithm>

namespace snooker::text {

namespace {

const char* groupName(int group) {
    switch (static_cast<BallGroup>(group)) {
        case BallGroup::Solid: return tr("Solids");
        case BallGroup::Stripe: return tr("Stripes");
        default: return tr("8-ball");
    }
}

// Snooker's fouls are announced as "Foul: ...".
std::string announced(const FoulCause& cause) {
    const std::string s = foulText(cause);
    return cause.code >= FoulCode::TouchingBallMoved ? trf("Foul: {0}", {s}) : s;
}

const char* snookerOnName(const BallOn& on) {
    return on.kind == BallOnKind::AnyColour ? tr("Colour") : colourName(static_cast<BallColor>(on.value));
}

std::string joined(const std::string& a, const std::string& b) { return a + (chinese() ? "，" : " | ") + b; }

} // namespace

const char* colourName(BallColor c) {
    switch (c) {
        case BallColor::Red: return tr("Red");
        case BallColor::Yellow: return tr("Yellow");
        case BallColor::Green: return tr("Green");
        case BallColor::Brown: return tr("Brown");
        case BallColor::Blue: return tr("Blue");
        case BallColor::Pink: return tr("Pink");
        case BallColor::Black: return tr("Black");
        case BallColor::Cue: break;
    }
    return "";
}

std::string foulText(const FoulCause& cause) {
    const std::string n = std::to_string(cause.arg);
    switch (cause.code) {
        case FoulCode::None: break;
        case FoulCode::CueBallPotted: return tr("Scratch - cue ball potted");
        case FoulCode::BallOffTable: return tr("Ball jumped off the table");
        case FoulCode::NoBallHit: return tr("No ball contacted");
        case FoulCode::WrongGroupFirst: return trf("Wrong ball first ({0})", {groupName(cause.arg)});
        case FoulCode::WrongBallFirst: return trf("Wrong ball first - the {0} was on", {n});
        case FoulCode::NoRail: return tr("No rail after contact");
        case FoulCode::BreakTooFewRails: return tr("Illegal break - fewer than 4 balls reached a rail");
        case FoulCode::BreakMissedRack: return tr("The break missed the rack");
        case FoulCode::BreakRailsShort: return trf("Only {0} of 4 balls reached a cushion", {n});
        case FoulCode::ClockExpired:
        case FoulCode::SnookerClockExpired: return tr("Shot clock expired");
        case FoulCode::TouchingBallMoved: return tr("Push shot (moved touching ball)");
        case FoulCode::InOff: return tr("Cue ball potted (In-Off)");
        case FoulCode::MissedBallOn: return tr("Failed to hit a ball on");
        case FoulCode::WrongColourFirst: return trf("Hit {0} first", {colourName(static_cast<BallColor>(cause.arg))});
        case FoulCode::JumpedBall: return trf("Jumped over {0}", {colourName(static_cast<BallColor>(cause.arg))});
        case FoulCode::WrongColourPotted: return trf("Potted {0} out of turn", {colourName(static_cast<BallColor>(cause.arg))});
    }
    return {};
}

std::string ballOnText(const BallOn& on) {
    switch (on.kind) {
        case BallOnKind::None: break;
        case BallOnKind::Break: return tr("Break");
        case BallOnKind::OpenTable: return tr("Open table");
        case BallOnKind::Solids: return tr("On solids");
        case BallOnKind::Stripes: return tr("On stripes");
        case BallOnKind::Eight: return tr("On 8-ball");
        case BallOnKind::Lowest: return trf("On the {0}", {std::to_string(on.value)});
        case BallOnKind::FreeBall: return tr("Free ball");
        case BallOnKind::AnyColour: return tr("On colour");
        case BallOnKind::Colour:
            switch (static_cast<BallColor>(on.value)) {
                case BallColor::Red: return tr("On red");
                case BallColor::Yellow: return tr("On yellow");
                case BallColor::Green: return tr("On green");
                case BallColor::Brown: return tr("On brown");
                case BallColor::Blue: return tr("On blue");
                case BallColor::Pink: return tr("On pink");
                case BallColor::Black: return tr("On black");
                case BallColor::Cue: break;
            }
    }
    return {};
}

std::string noticeText(const Notice& n, bool placing, int activePlayer, const std::array<std::string, 2>& names) {
    const auto name = [&](int player) -> std::string {
        const int p = std::clamp(player, 0, 1);
        const std::string& given = names[static_cast<std::size_t>(p)];
        return given.empty() ? (p == 0 ? tr("Player 1") : tr("Player 2")) : given;
    };
    const std::string who = name(n.player), at = name(activePlayer), foul = announced(n.foul);
    const std::string a = std::to_string(n.a), value = std::to_string(n.on.value);

    switch (n.id) {
        case NoticeId::None: break;
        case NoticeId::ToBreak:
            return placing ? trf("{0} to break - place the cue ball behind the head string", {who}) : trf("{0} to break", {who});
        case NoticeId::ToShoot:
            return n.on.kind == BallOnKind::Lowest ? trf("{0} to shoot - Lowest: {1}", {who, value}) : trf("{0} to shoot", {who});
        case NoticeId::Continues:
            if (n.on.kind == BallOnKind::Lowest) return trf("{0} continues - Lowest: {1}", {who, value});
            if (n.on.kind == BallOnKind::Solids || n.on.kind == BallOnKind::Stripes)
                return trf("{0} continues on {1}", {who, n.on.kind == BallOnKind::Solids ? tr("Solids") : tr("Stripes")});
            return trf("{0} continues - table open", {who});
        case NoticeId::BallInHand: {
            std::string s = !placing ? trf("{0} to shoot", {who})
                            : n.kitchen ? trf("{0} has ball in hand behind the head string", {who})
                                        : trf("{0} has ball in hand", {who});
            if (n.foul.any()) s = foul + (chinese() ? "，" : " - ") + s;
            return n.warned < 0 ? s : joined(s, trf("WARNING: {0} is on two fouls", {name(n.warned)}));
        }
        case NoticeId::EightWins: return trf("8-ball potted - {0} wins the rack!", {who});
        case NoticeId::EightLoses:
            switch (static_cast<EightLoss>(n.a)) {
                case EightLoss::OnFoul: return trf("8-ball potted on a foul - {0} wins the rack", {who});
                case EightLoss::Early: return trf("8-ball potted early - {0} wins the rack", {who});
                case EightLoss::NotCalled: return trf("8-ball potted without a called pocket - {0} wins the rack", {who});
                case EightLoss::WrongPocket: return trf("8-ball potted in the wrong pocket - {0} wins the rack", {who});
            }
            break;
        case NoticeId::NineWins: return trf("9-ball potted - {0} wins the rack!", {who});
        case NoticeId::ThirdFoul: return trf("{0} - third consecutive foul: {1} wins the rack", {foul, who});
        case NoticeId::PushOutDeclared: return trf("Push-out declared - {0} to shoot", {who});
        case NoticeId::PushOutPlayed: return trf("Push-out played - {0}: play from here or pass it back?", {who});
        case NoticeId::RackWon:
            switch (static_cast<RackResult>(n.a)) {
                case RackResult::BigGold: return trf("Big Gold - {0} wins the rack", {who});
                case RackResult::SmallGold: return trf("Small Gold - {0} wins the rack", {who});
                case RackResult::Win: return trf("Win - {0} wins the rack", {who});
                case RackResult::ThreeFouls: return trf("Three fouls - {0} wins the rack", {who});
                case RackResult::Conceded: return trf("Conceded - {0} wins the rack", {who});
                case RackResult::None: break;
            }
            break;
        case NoticeId::BreakFoulChoice: return trf("{0} - {1} to choose", {foul, who});
        case NoticeId::WeakBreak: return trf("Weak break: {1} of 3 - {0} to choose", {who, a});
        case NoticeId::Conceded: return trf("{0} conceded the frame", {who});
        case NoticeId::MatchWon: return trf("{0} wins the match {1}-{2}", {who, a, std::to_string(n.b)});

        case NoticeId::PlaceToBreakOff: return placing ? tr("Place cue ball in the D to break off") : trf("{0} to break off", {at});
        case NoticeId::ColoursDrill:
            return placing ? tr("Colours Clearance Drill - Place cue ball in D (Yellow on)") : tr("Colours Clearance Drill - Yellow on");
        case NoticeId::LineUpDrill: return tr("Line-Up Drill - Pot Red, then nominate a Colour");
        case NoticeId::SoloPractice: return placing ? tr("Solo Practice - Place cue ball in the D") : tr("Solo Practice");
        case NoticeId::FreePractice: return placing ? tr("Free Practice - place the cue ball in the D") : tr("Free Practice");
        case NoticeId::RespottedBlack:
            return placing ? tr("SCORES TIED - Re-Spotted Black! Place cue ball in D") : tr("SCORES TIED - Re-Spotted Black!");
        case NoticeId::FoulEndsFrame: return trf("{0} - Frame won by {1}", {foul, who});
        case NoticeId::ThirdMiss: return trf("3 Consecutive Misses (un-snookered) - Frame forfeited to {0}", {who});
        case NoticeId::FoulPoints: {
            std::string s = trf("{0} (+{1} pts to {2})", {foul, a, who == "You" ? "you" : who});
            if (n.secondMiss) s = joined(s, tr("WARNING: 2nd Miss!"));
            return n.freeBall ? joined(s, tr("FREE BALL available")) : s;
        }
        case NoticeId::BlackWins: return trf("Final Black potted - {0} wins the frame!", {who});
        case NoticeId::BreakContinues: return trf("Break: {0} - {1} on", {a, snookerOnName(n.on)});
        case NoticeId::TurnWithOn:
            return who == "You" ? trf("Your turn - {1} on", {who, snookerOnName(n.on)}) : trf("{0}'s turn - {1} on", {who, snookerOnName(n.on)});
        case NoticeId::ClockEndsFrame: return trf("{0} on the re-spotted black - {1} wins the frame", {foul, who});
        case NoticeId::MissReplay: return trf("Foul & a Miss - Positions restored; {0} to replay", {who});
        case NoticeId::PlaceInD: return placing ? trf("{0} - Place cue ball in the D", {who}) : trf("{0} to play", {who});
        case NoticeId::PlayFreeBall: return trf("{0} - FREE BALL (select any ball or play ball on)", {who});
        case NoticeId::ToPlay: return trf("{0} to play", {who});
        case NoticeId::ShortBreak: return trf("Weak break: {1} of 4 balls to a cushion - {0} to choose", {who, a});
        case NoticeId::EightOnBreak:
            return n.foul.any() ? trf("{0} - {1} to choose", {foul, who}) : trf("8-ball on the break - {0} to choose", {who});
    }
    return {};
}

} // namespace snooker::text
