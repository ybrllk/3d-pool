#pragma once

#include "net/codec.hpp"
#include "net/line.hpp"

#include <deque>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace snooker::net {

// Both players need the same one. Raise it with any change to the messages, the rules or the physics
// (the numbers in tests/test_same_everywhere.cpp tell of the last).
inline constexpr int kOnlineVersion = 7; // 3: the players' cues go across; 4: their cards; 5: their ranks; 6: the American table; 7: American 8-ball

// A match against a friend, from the room to the rematch. Both PCs play the same match from the same
// list of actions (core/match_action.hpp). Whoever's turn it is adds to the list, so its order is never
// in doubt. After a shot, the PC of the player who took it adds what came out; where the friend's
// differs, that is taken over and counted. What is lost on the way is sent again, so a line that broke
// takes the match up where it stopped.
class FriendMatch {
public:
    static constexpr double kWaitForFriend = 120.0; // Then the match ends without a winner
    static constexpr double kSilence = 6.0;         // Without a word from them: taken for gone
    static constexpr double kMeeting = 3.0;         // s before the first match in which no clock runs: the players' cards are shown

    enum class Stage : uint8_t { Waiting, Room, Playing, Over };
    enum class End : uint8_t { None, YouLeft, FriendLeft, FriendGone, OtherVersion, LineTrouble, OutOfStep };

    // The player who made the room picks the settings and is player 0.
    static std::unique_ptr<FriendMatch> host(std::unique_ptr<Line> line, const std::string& name, const MatchConfig& settings);
    static std::unique_ptr<FriendMatch> guest(std::unique_ptr<Line> line, const std::string& name);

    // Runs the line and, once it is being played, the match. Call instead of match.update().
    void update(double dt, MatchController& match);

    Stage stage() const { return stage_; }
    End end() const { return end_; }
    Line::Trouble trouble() const { return line_->trouble(); }
    bool hosting() const { return host_; }
    int seat() const { return host_ ? 0 : 1; }
    const std::string& name() const { return name_; }
    const std::string& friendName() const { return friendName_; } // Empty until it is known
    const std::optional<MatchConfig>& settings() const { return settings_; }

    // The styles of the player's cues, at any time; they count from the next match on. What comes from the friend may be
    // any numbers.
    void setCues(const CueStyles& styles);
    const CueStyles& cues() const { return cues_; } // As this match began
    const CueStyles& friendCues() const { return friendCues_; }

    // The player's card, from before the room is full. The friend's is as they sent it: words that may mean nothing.
    void setCard(const CardWords& card) { card_ = card; }
    const CardWords& friendCard() const { return friendCard_; }

    // In the room, and for another match after one: it starts when both are ready.
    void setReady(bool ready);
    bool ready() const { return want_ == matchNo_ + 1; }
    bool friendReady() const { return friendWant_ == matchNo_ + 1; }
    int matchesStarted() const { return matchNo_; } // Goes up by one as each match begins

    // Between racks: the next one starts when both have asked for it.
    void askNextRack(const MatchController& match) { wantRack_ = match.frameNumber() + 1; }
    bool askedNextRack(const MatchController& match) const { return wantRack_ == match.frameNumber() + 1; }

    bool friendAskedNextRack(const MatchController& match) const { return friendWantRack_ == match.frameNumber() + 1; }

    bool myTurn(const MatchController& match) const; // To shoot, place or choose, with nothing in the way
    bool act(MatchController& match, const MatchAction& action); // False if it is not the time for it
    void show(const AimView& aim) { aim_ = aim; }     // Each frame of the player's own turn
    const std::optional<AimView>& friendAim() const { return shown_; } // On theirs

    bool lost() const { return stage_ == Stage::Playing && lostFor_ > 0.0 && !matchDone_; }
    bool ownLineLost() const { return !line_->online(); }
    double secondsLeft() const { return kWaitForFriend - lostFor_; } // While lost
    int delayMs() const { return delayMs_; } // There and back; -1 until it is known
    int corrections() const { return corrections_; }
    static constexpr int kMostCorrections = 3; // In one match. Two whole copies never need one

    void leave(); // Tells the friend

private:
    FriendMatch(std::unique_ptr<Line> line, bool host, const std::string& name, std::optional<MatchConfig> settings);

    enum class Type : uint8_t { Hello, Status, Start, Entry, Aim, Leave, Last = Leave };
    struct Entry {
        int index = 0;
        bool result = false; // The table after a shot, not an action
        Bytes body;
        double sentAt = -1e9;
    };
    struct Status {
        int matchNo = 0, have = 0, want = 0, wantRack = 0;
        uint32_t time = 0, echo = 0; // The sender's clock (ms), and the last one it got from here
        int held = 0;                // For how long it had it
        CueStyles cues{};
    };
    template <class A, class S> static void statusFields(A& a, S& s);

    std::unique_ptr<Line> line_;
    bool host_ = false;
    std::string name_, friendName_;
    CardWords card_{}, friendCard_{};
    std::optional<MatchConfig> settings_;
    Stage stage_ = Stage::Waiting;
    End end_ = End::None;
    double now_ = 0.0;

    // The friend
    bool there_ = false;
    double heardAt_ = 0.0;
    double lostFor_ = 0.0;
    int friendWant_ = 0, friendWantRack_ = 0;
    uint32_t friendTime_ = 0;
    double friendTimeAt_ = 0.0;
    int delayMs_ = -1;

    // The match
    CueStyles cues_{}, friendCues_{};       // Of this match
    CueStyles nextCues_{}, friendNextCues_{}; // Of the one after it
    int matchNo_ = 0;
    double begunAt_ = 0.0;
    int want_ = 0, wantRack_ = 0;
    double startSentAt_ = -1e9;
    int next_ = 0;                // Number of the next entry of the list, whoever makes it
    std::deque<Entry> mine_;      // That the friend may not have yet
    std::vector<bool> wasMine_;
    std::deque<Entry> waiting_;   // Theirs, for when the balls have come to rest here
    bool myShot_ = false, theirShot_ = false; // Whose result is still to come
    bool matchDone_ = false;
    int corrections_ = 0, correctedNow_ = 0; // Ever, and in this match

    double helloAt_ = -1e9, statusAt_ = -1e9, aimAt_ = -1e9;
    bool tellNow_ = false; // Something in the status has changed
    std::optional<AimView> aim_, aimSent_, aimSeen_, shown_;

    void send(Type type, const Bytes& body);
    void finish(End end);
    void freeSeat();
    void beginMatch(MatchController& match);
    void append(bool result, Bytes body);
    void sendEntry(Entry& e);
    void take(const Bytes& message, MatchController& match);
    void takeStatus(const Status& s);
    void playWaiting(MatchController& match, bool resting);
    void watchFriend(double dt);
    void talk(MatchController& match);
    void easeAim(double dt, MatchController& match);
};

} // namespace snooker::net
