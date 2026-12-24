#include "net/friend_match.hpp"

#include <algorithm>
#include <cmath>

namespace snooker::net {

namespace {

constexpr uint32_t kGreeting = 0x4B38424CU; // "LB8K"
constexpr double kStatusEvery = 1.0, kHelloEvery = 1.0;
constexpr double kAimEvery = 0.05, kAimAtLeast = 0.5;
constexpr double kAgain = 1.5;    // An entry they still do not have after this long goes again
constexpr int kMostAgain = 24;    // At once
constexpr int kMostMessages = 256; // Read in one frame
constexpr std::size_t kMostWaiting = 4096;

double wrapped(double a) {
    constexpr double kPi = 3.14159265358979323846;
    return a - 2.0 * kPi * std::floor((a + kPi) / (2.0 * kPi));
}

} // namespace

std::unique_ptr<FriendMatch> FriendMatch::host(std::unique_ptr<Line> line, const std::string& name, const MatchConfig& settings) {
    MatchConfig c = settings;
    c.playMode = PlayMode::Local2Player;
    c.clockIsCalled = true;
    c.aiPersona.reset();
    c.drill.reset();
    return std::unique_ptr<FriendMatch>(new FriendMatch(std::move(line), true, name, c));
}

std::unique_ptr<FriendMatch> FriendMatch::guest(std::unique_ptr<Line> line, const std::string& name) {
    return std::unique_ptr<FriendMatch>(new FriendMatch(std::move(line), false, name, std::nullopt));
}

FriendMatch::FriendMatch(std::unique_ptr<Line> line, bool host, const std::string& name, std::optional<MatchConfig> settings)
    : line_(std::move(line)), host_(host), name_(cleanName(name)), settings_(std::move(settings)) {}

template <class A, class C> static void cueFields(A& a, C& cues) {
    for (auto& style : cues) a.whole(style, INT32_MIN, INT32_MAX);
}

template <class A, class S> void FriendMatch::statusFields(A& a, S& s) {
    a.whole(s.matchNo, 0, 1 << 20), a.whole(s.have, 0, 1 << 24), a.whole(s.want, 0, 1 << 20), a.whole(s.wantRack, 0, 1 << 20);
    a.whole(s.time, INT32_MIN, INT32_MAX), a.whole(s.echo, INT32_MIN, INT32_MAX), a.whole(s.held, 0, INT32_MAX);
    cueFields(a, s.cues);
}

// ------------------------------------------------------------------------------------------- the line
void FriendMatch::send(Type type, const Bytes& body) {
    Bytes m;
    m.reserve(body.size() + 1);
    m.push_back(static_cast<uint8_t>(type));
    m.insert(m.end(), body.begin(), body.end());
    line_->send(m);
}

void FriendMatch::finish(End end) {
    if (stage_ == Stage::Over) return;
    stage_ = Stage::Over;
    end_ = end;
    shown_.reset();
}

void FriendMatch::leave() {
    if (stage_ == Stage::Over) return;
    send(Type::Leave, {});
    line_->update(0.0);
    finish(End::YouLeft);
}

void FriendMatch::setReady(bool ready) {
    want_ = ready ? matchNo_ + 1 : 0;
    tellNow_ = true;
}

void FriendMatch::setCues(const CueStyles& styles) {
    if (ready() || nextCues_ == styles) return; // The match may begin over there at any moment
    nextCues_ = styles;
    tellNow_ = true;
}

void FriendMatch::update(double dt, MatchController& match) {
    now_ += dt;
    line_->update(dt);
    if (stage_ != Stage::Over) {
        Bytes m;
        for (int i = 0; i < kMostMessages && stage_ != Stage::Over && line_->receive(m); ++i) take(m, match);
        if (stage_ != Stage::Over) watchFriend(dt);
        if (stage_ != Stage::Over) talk(match);
    }
    if (matchNo_ == 0) return;

    const bool simulating = match.phase() == TurnPhase::Simulating;
    match.holdShotClock(stage_ == Stage::Over || lost() || theirShot_ || !waiting_.empty() || (matchNo_ == 1 && now_ - begunAt_ < kMeeting));
    // Behind the friend: this PC was busy for a moment. Hurry through what they have already seen.
    for (int i = simulating && !waiting_.empty() ? 3 : 1; i > 0; --i) match.update(dt);
    if (stage_ != Stage::Playing) return;
    if (myShot_ && match.phase() != TurnPhase::Simulating) {
        myShot_ = false;
        append(true, pack(match.snapshot()));
    }
    playWaiting(match, simulating);
    matchDone_ = match.phase() == TurnPhase::MatchOver && !theirShot_;
    if (stage_ != Stage::Playing) return;
    if (myTurn(match) && match.clockExpired()) act(match, MatchAction::of(MatchAction::Kind::TimeFoul));
    if (host_ && match.phase() == TurnPhase::FrameOver && !theirShot_ && waiting_.empty() && askedNextRack(match) &&
        friendAskedNextRack(match)) {
        const MatchAction next = MatchAction::of(MatchAction::Kind::NextRack);
        if (apply(match, next)) append(false, pack(next));
    }
    easeAim(dt, match);
}

void FriendMatch::watchFriend(double dt) {
    if (line_->trouble() != Line::Trouble::None) return finish(End::LineTrouble);
    const bool here = line_->friendHere() && now_ - heardAt_ < kSilence;
    if (here && !there_) { // Back again: let them say what they are missing
        for (Entry& e : mine_) e.sentAt = -1e9;
        startSentAt_ = -1e9;
    }
    there_ = here;
    if (here) {
        lostFor_ = 0.0;
        if (stage_ == Stage::Waiting && !friendName_.empty() && settings_) stage_ = Stage::Room;
        return;
    }
    if (stage_ == Stage::Room) freeSeat(); // Nothing has begun
    if (stage_ != Stage::Playing) return;
    lostFor_ += dt;
    if (lostFor_ >= kWaitForFriend || (matchDone_ && lostFor_ > kSilence)) finish(End::FriendGone);
}

void FriendMatch::freeSeat() {
    stage_ = Stage::Waiting;
    friendName_.clear();
    friendCard_ = {};
    want_ = friendWant_ = 0;
    friendTime_ = 0; // Somebody else may come, with another clock
    delayMs_ = -1;
    friendNextCues_ = {};
    there_ = false;
    if (!host_) settings_.reset();
}

void FriendMatch::talk(MatchController& match) {
    if (!line_->friendHere()) return;
    if (stage_ != Stage::Playing && now_ - helloAt_ >= kHelloEvery) {
        helloAt_ = now_;
        Writer w;
        w.whole(static_cast<int32_t>(kGreeting), 0, 0), w.whole(kOnlineVersion, 0, 0);
        w.text(name_, kNameBytes);
        for (const std::string& word : card_) w.text(word, 255);
        w.flag(host_);
        if (host_) w.blob(pack(*settings_));
        send(Type::Hello, w.out);
    }
    if (host_ && stage_ != Stage::Waiting && ready() && friendReady() && (stage_ == Stage::Room || matchDone_)) {
        settings_->rngSeed = settings_->rngSeed * 6364136223846793005ULL + 1442695040888963407ULL;
        settings_->firstBreaker = matchNo_ == 0 ? static_cast<int>(settings_->rngSeed >> 63) : 1 - settings_->firstBreaker;
        beginMatch(match);
        startSentAt_ = -1e9;
    }
    if (tellNow_ || now_ - statusAt_ >= kStatusEvery) {
        tellNow_ = false;
        statusAt_ = now_;
        Status s{matchNo_, next_, want_, wantRack_, static_cast<uint32_t>(std::fmod(now_ * 1000.0, 2147483648.0)), friendTime_,
                 static_cast<int>((now_ - friendTimeAt_) * 1000.0), nextCues_};
        Writer w;
        statusFields(w, s);
        send(Type::Status, w.out);
    }
    if (aim_ && myTurn(match) && now_ - aimAt_ >= kAimEvery && (!aimSent_ || !(*aimSent_ == *aim_) || now_ - aimAt_ >= kAimAtLeast)) {
        aimAt_ = now_;
        aimSent_ = aim_;
        Writer w;
        w.whole(matchNo_, 0, 0), w.whole(next_, 0, 0);
        w.blob(pack(*aim_));
        send(Type::Aim, w.out);
    }
    aim_.reset();
}

// ------------------------------------------------------------------------------------------- the match
void FriendMatch::beginMatch(MatchController& match) {
    ++matchNo_;
    begunAt_ = now_;
    match.startMatch(*settings_);
    stage_ = Stage::Playing;
    cues_ = nextCues_;
    friendCues_ = friendNextCues_;
    next_ = 0;
    mine_.clear(), wasMine_.clear(), waiting_.clear();
    myShot_ = theirShot_ = matchDone_ = false;
    wantRack_ = friendWantRack_ = 0;
    lostFor_ = 0.0;
    correctedNow_ = 0;
    aim_.reset(), aimSent_.reset(), aimSeen_.reset(), shown_.reset();
    tellNow_ = true;
}

bool FriendMatch::myTurn(const MatchController& match) const {
    return stage_ == Stage::Playing && lostFor_ == 0.0 && !theirShot_ && waiting_.empty() && playerToAct(match) == seat();
}

bool FriendMatch::act(MatchController& match, const MatchAction& wanted) {
    if (!myTurn(match) || wanted.kind == MatchAction::Kind::NextRack) return false;
    MatchAction action = wanted;
    // The rules look at the cue ball, which may still be in the player's hand
    if (action.kind == MatchAction::Kind::TimeFoul) action.pos = {match.table().cueBall().pos.x, match.table().cueBall().pos.z};
    if (!apply(match, action)) return false;
    myShot_ = action.kind == MatchAction::Kind::Shot;
    append(false, pack(action));
    return true;
}

void FriendMatch::append(bool result, Bytes body) {
    mine_.push_back({next_++, result, std::move(body)});
    wasMine_.push_back(true);
    aimSent_.reset();
    if (line_->friendHere()) sendEntry(mine_.back());
}

void FriendMatch::sendEntry(Entry& e) {
    e.sentAt = now_;
    Writer w;
    w.whole(matchNo_, 0, 0), w.whole(e.index, 0, 0);
    w.flag(e.result);
    w.blob(e.body);
    send(Type::Entry, w.out);
}

// One action at a time, and none as the balls come to rest: the screen has to see every shot's end.
void FriendMatch::playWaiting(MatchController& match, bool resting) {
    bool played = resting;
    while (!waiting_.empty() && match.phase() != TurnPhase::Simulating && (waiting_.front().result || !played)) {
        const Entry e = std::move(waiting_.front());
        waiting_.pop_front();
        aimSeen_.reset(), shown_.reset();
        if (e.result != theirShot_) return finish(End::OutOfStep);
        if (e.result) {
            theirShot_ = false;
            if (pack(match.snapshot()) == e.body) continue;
            const auto theirs = unpackSnapshot(e.body, match);
            if (!theirs) return finish(End::OutOfStep);
            const auto won = match.snapshot().framesWon;
            if (++correctedNow_ > kMostCorrections || theirs->framesWon[0] + theirs->framesWon[1] > won[0] + won[1] + 1) return finish(End::OutOfStep);
            ++corrections_;
            match.adopt(*theirs);
            continue;
        }
        played = true;
        const auto action = unpackAction(e.body);
        if (!action) return finish(End::OutOfStep);
        const bool next = action->kind == MatchAction::Kind::NextRack;
        if ((next ? host_ : playerToAct(match) != 1 - seat()) || !apply(match, *action)) return finish(End::OutOfStep);
        theirShot_ = action->kind == MatchAction::Kind::Shot;
    }
}

// ------------------------------------------------------------------------------------------- what comes in
void FriendMatch::take(const Bytes& message, MatchController& match) {
    if (message.empty() || message.size() > kMaxMessage || message[0] > static_cast<uint8_t>(Type::Last)) return;
    Reader r(std::span<const uint8_t>{message}.subspan(1));
    switch (static_cast<Type>(message[0])) {
        case Type::Hello: {
            int32_t greeting = 0;
            int version = 0;
            r.whole(greeting, INT32_MIN, INT32_MAX), r.whole(version, 0, 1 << 20);
            if (!r.ok() || greeting != static_cast<int32_t>(kGreeting)) return;
            heardAt_ = now_;
            if (version != kOnlineVersion) return finish(End::OtherVersion); // The rest may look different
            std::string name;
            bool hosting = false;
            Bytes settings;
            CardWords card{};
            r.text(name, kNameBytes);
            for (std::string& word : card) r.text(word, 255);
            r.flag(hosting);
            if (hosting) r.blob(settings);
            if (!r.done() || hosting == host_ || stage_ == Stage::Playing) return;
            const auto c = hosting ? unpackSettings(settings) : settings_;
            if (!c) return;
            settings_ = c;
            friendCard_ = cleanCard(card);
            friendName_ = cleanName(name);
            if (friendName_.empty()) friendName_ = "?";
            return;
        }
        case Type::Status: {
            Status s{};
            statusFields(r, s);
            if (r.done()) takeStatus(s);
            return;
        }
        case Type::Start: {
            int matchNo = 0;
            Bytes settings;
            CueStyles cues{};
            r.whole(matchNo, 1, 1 << 20), r.blob(settings);
            cueFields(r, cues);
            if (!r.done() || host_ || matchNo != matchNo_ + 1) return;
            // Only when it was asked for, and not out of the middle of another
            if (stage_ == Stage::Waiting || !ready() || (stage_ == Stage::Playing && match.phase() != TurnPhase::MatchOver)) return;
            const auto c = unpackSettings(settings);
            if (!c) return;
            heardAt_ = now_;
            settings_ = c;
            friendNextCues_ = cues; // The last word of theirs may have been lost
            beginMatch(match);
            return;
        }
        case Type::Entry: {
            int matchNo = 0;
            Entry e{};
            r.whole(matchNo, 0, 1 << 20), r.whole(e.index, 0, 1 << 24);
            r.flag(e.result), r.blob(e.body);
            if (!r.done() || stage_ != Stage::Playing || matchNo != matchNo_) return;
            heardAt_ = now_;
            if (e.index < next_ && wasMine_[static_cast<std::size_t>(e.index)]) return finish(End::OutOfStep);
            if (e.index != next_) return; // Had it, or one before it is missing: that comes again
            if (waiting_.size() >= kMostWaiting) return finish(End::OutOfStep);
            waiting_.push_back(std::move(e));
            wasMine_.push_back(false);
            ++next_;
            tellNow_ = true;
            return;
        }
        case Type::Aim: {
            int matchNo = 0, index = 0;
            Bytes body;
            r.whole(matchNo, 0, 1 << 20), r.whole(index, 0, 1 << 24), r.blob(body);
            if (!r.done() || stage_ != Stage::Playing || matchNo != matchNo_ || index != next_ || !waiting_.empty()) return;
            heardAt_ = now_;
            if (const auto aim = unpackAim(body)) aimSeen_ = aim;
            return;
        }
        case Type::Leave:
            if (!r.done()) return;
            if (host_ && matchNo_ == 0) return freeSeat(); // The room stays open for another try
            finish(End::FriendLeft);
            return;
    }
}

void FriendMatch::takeStatus(const Status& s) {
    heardAt_ = now_;
    if (friendTime_ != 0 && static_cast<int32_t>(s.time - friendTime_) < 0) return; // An old one
    friendTime_ = s.time;
    friendTimeAt_ = now_;
    friendWant_ = s.want;
    friendNextCues_ = s.cues;
    if (s.echo != 0) {
        const double back = std::fmod(now_ * 1000.0, 2147483648.0) - static_cast<double>(s.echo) - s.held;
        if (back >= 0.0 && back < 60000.0)
            delayMs_ = delayMs_ < 0 ? static_cast<int>(back) : static_cast<int>(0.7 * delayMs_ + 0.3 * back);
    }
    if (host_ && stage_ == Stage::Playing && s.matchNo == matchNo_ - 1 && now_ - startSentAt_ >= kAgain) {
        startSentAt_ = now_;
        Writer w;
        w.whole(matchNo_, 0, 0);
        w.blob(pack(*settings_));
        cueFields(w, cues_);
        send(Type::Start, w.out);
    }
    if (s.matchNo != matchNo_) return;
    friendWantRack_ = s.wantRack;
    while (!mine_.empty() && mine_.front().index < s.have) mine_.pop_front();
    int again = 0;
    for (Entry& e : mine_) {
        if (now_ - e.sentAt < kAgain) continue;
        if (++again > kMostAgain) break;
        sendEntry(e);
    }
}

void FriendMatch::easeAim(double dt, MatchController& match) {
    if (!aimSeen_ || theirShot_ || playerToAct(match) != 1 - seat()) return shown_.reset();
    const AimView& to = *aimSeen_;
    if (!shown_ || shown_->placing != to.placing) {
        shown_ = to;
    } else {
        AimView& v = *shown_;
        const double k = 1.0 - std::exp(-dt * 18.0);
        const auto ease = [k](double& a, double b) { a += (b - a) * k; };
        v.shot.aimYaw += wrapped(to.shot.aimYaw - v.shot.aimYaw) * k;
        ease(v.shot.elevationDeg, to.shot.elevationDeg);
        ease(v.shot.tipOffsetX, to.shot.tipOffsetX), ease(v.shot.tipOffsetY, to.shot.tipOffsetY);
        ease(v.gap, to.gap), ease(v.power, to.power);
        ease(v.cueBall.x, to.cueBall.x), ease(v.cueBall.z, to.cueBall.z);
        v.pocket = to.pocket;
        v.cue = to.cue;
    }
    // Where the ball and the call end up comes with the action itself
    if (shown_->placing) match.setCueBallPosition(shown_->cueBall);
    else match.setCalledPocket(shown_->pocket);
}

} // namespace snooker::net
