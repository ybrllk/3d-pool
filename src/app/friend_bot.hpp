#pragma once

#include "app/cues/cue_rack.hpp"
#include "core/ai_player.hpp"
#include "core/match_controller.hpp"
#include "net/friend_match.hpp"

#include <memory>
#include <string>

namespace snooker::app {

// Joins a room and plays, from a match of its own in the same process: the friend in preview pictures
// and in the E2E suite. All that passes between the two goes over the real line.
class FriendBot {
public:
    FriendBot(std::unique_ptr<net::Line> line, const std::string& name) : line_(net::FriendMatch::guest(std::move(line), name)) {
        me_.configure(AIDifficulty::Medium, 11);
        line_->setCues({cues::styleIndex("jade"), cues::styleIndex("ember"), cues::styleIndex("voltage"), cues::styleIndex("jade")});
        line_->setCard({"porcelain", "lanterns", "nightowl", "9", "lanterns"});
    }
    void update(double dt);

    double aimFor = 1.0;   // Seconds with the cue out before each shot
    bool plays = true;     // False: stays with the cue out
    bool wantsMore = true; // Ready for the next rack and for a rematch
    const MatchController& match() const { return mc_; }
    net::FriendMatch& line() { return *line_; }

private:
    std::unique_ptr<net::FriendMatch> line_;
    MatchController mc_;
    AIPlayer me_;
    AIPlayer::ShotPlan plan_{};
    bool planned_ = false;
    double aimed_ = 0.0;
};

} // namespace snooker::app
