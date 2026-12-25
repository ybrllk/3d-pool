#include "app/launch_options.hpp"

#include "app/career/looks.hpp"
#include "app/cues/cue_rack.hpp"
#include "app/dev_account.hpp"
#include "app/rooms/room_looks.hpp"

#include "core/training.hpp"
#include "net/room_line.hpp"

#include <cctype>
#include <charconv>
#include <cstdlib>
#include <initializer_list>
#include <system_error>

namespace snooker::app {

namespace {
std::string lower(std::string s) {
    for (auto& c : s) c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));
    return s;
}
} // namespace

std::string parseLaunchOptions(int argc, char** argv, LaunchOptions& o) {
    auto oneOf = [](const std::string& v, std::initializer_list<const char*> ok) {
        for (const char* k : ok)
            if (v == k) return true;
        return false;
    };
    for (int i = 1; i < argc; ++i) {
        const std::string a = argv[i];
        auto value = [&](std::string& out) -> bool {
            if (i + 1 >= argc) return false;
            out = argv[++i];
            return true;
        };
        auto number = [&](int& out) -> bool {
            std::string v;
            if (!value(v)) return false;
            char* end = nullptr;
            const long n = std::strtol(v.c_str(), &end, 10);
            if (end == v.c_str() || *end != '\0' || n < 64 || n > 16384) return false;
            out = static_cast<int>(n);
            return true;
        };
        std::string v;
        if (a == "--nomenu") o.noMenu = true;
        else if (a == "--no-audio") o.noAudio = true;
        else if (a == "--e2e-suite") o.e2eSuite = true;
        else if (kDevAccount && a == "--dev") o.dev = true;
        else if (a == "--mode") {
            if (!value(v)) return "--mode needs a value";
            v = lower(v);
            if (v == "nineball" || v == "9-ball") v = "9ball";
            if (v == "heyball" || v == "8-ball") v = "8ball";
            if (!oneOf(v, {"8ball", "9ball", "9ball-cn", "snooker"})) return "unknown --mode '" + v + "'";
            o.mode = v;
        } else if (a == "--table") {
            if (!value(v)) return "--table needs a value";
            v = lower(v);
            if (!oneOf(v, {"9ft", "12ft"})) return "unknown --table '" + v + "'";
            o.table = v;
        } else if (a == "--play") {
            if (!value(v)) return "--play needs a value";
            v = lower(v);
            if (!oneOf(v, {"2p", "ai", "practice"})) return "unknown --play '" + v + "'";
            o.play = v;
        } else if (a == "--ai") {
            if (!value(v)) return "--ai needs a value";
            v = lower(v);
            if (!oneOf(v, {"easy", "medium", "pro"})) return "unknown --ai '" + v + "'";
            o.ai = v;
        } else if (a == "--lang") {
            if (!value(v)) return "--lang needs a value";
            v = lower(v);
            if (!oneOf(v, {"en", "zh"})) return "unknown --lang '" + v + "'";
            o.lang = v;
        } else if (a == "--quality") {
            if (!value(v)) return "--quality needs a value";
            v = lower(v);
            if (!oneOf(v, {"low", "medium", "high", "ultra"})) return "unknown --quality '" + v + "'";
            o.quality = v;
        } else if (a == "--view") {
            if (!value(v)) return "--view needs a value";
            v = lower(v);
            if (!oneOf(v, {"0", "1", "2", "3", "hero", "cue", "orbit", "overhead", "pocket", "side_pocket", "legs", "side_elevated"}))
                return "unknown --view '" + v + "'";
            o.view = v;
        } else if (a == "--overlay") {
            if (!value(v)) return "--overlay needs a value";
            v = lower(v);
            if (!oneOf(v, {"opening", "opening_break", "opening_scatter", "opening_eight", "roll_eight", "roll_nine", "roll_gold", "roll_red", "circle_open", "circle_close", "ranks", "rank_home", "rank_unfinished", "rank_entrance", "rank_up", "rank_new", "rank_lost", "pause", "controls", "perf", "career", "cues", "card", "card_back", "card_backgrounds", "card_titles", "card_balls", "card_entrances", "card_rank", "card_ink", "card_koi", "card_sky", "card_blossom", "card_thunder", "card_win", "store", "store_gold", "store_card", "store_tables", "store_sets", "store_ask", "store_short", "entrance", "friend_entrance", "weak_break", "rack_end", "placing", "move_balls", "positions", "training", "new_here", "training_result", "opponent", "opponent_hit", "opponent_jump", "opponent_pushout", "jump_foul", "winning_shot", "match_result", "career_result", "match_point", "lag", "lag_turn", "lag_result", "unfinished", "story", "story_path", "story_scene", "story_choice", "story_card", "story_match", "story_result", "story_lost", "story_ending", "story_end", "online", "room", "friend_turn", "friend_lost", "friend_result"})) return "unknown --overlay '" + v + "'";
            o.overlay = v;
        } else if (a == "--pad") {
            if (!value(v)) return "--pad needs a value";
            v = lower(v);
            if (!oneOf(v, {"letters", "shapes", "swapped"})) return "unknown --pad '" + v + "'";
            o.pad = v;
        } else if (a == "--e2e-stages") {
            if (!value(o.e2eStages)) return "--e2e-stages needs names";
        } else if (a == "--cue") {
            if (!value(v)) return "--cue needs a value";
            v = lower(v);
            if (!cues::parseChoice(v)) return "unknown --cue '" + v + "'";
            o.cue = v;
        } else if (a == "--cloth") {
            if (!value(v)) return "--cloth needs a value";
            v = lower(v);
            if (career::cloths()[static_cast<std::size_t>(career::lookIndex(v))].id != v) return "unknown --cloth '" + v + "'";
            o.cloth = v;
        } else if (a == "--room") {
            if (!value(v)) return "--room needs a value";
            v = lower(v);
            if (!rooms::roomNamed(v)) return "unknown --room '" + v + "'";
            o.room = v;
        } else if (a == "--table-style") {
            if (!value(v)) return "--table-style needs a value";
            v = lower(v);
            if (!oneOf(v, {"classic", "xframe"})) return "unknown --table-style '" + v + "'";
            o.tableStyle = v;
        } else if (a == "--pockets") {
            if (!value(v)) return "--pockets needs a value";
            v = lower(v);
            if (!oneOf(v, {"pro", "club", "standard"})) return "unknown --pockets '" + v + "'";
            o.pockets = v;
        } else if (a == "--width") {
            if (!number(o.width)) return "--width needs a number";
        } else if (a == "--height") {
            if (!number(o.height)) return "--height needs a number";
        } else if (a == "--server") {
            if (!value(o.server)) return "--server needs host:port";
            if (!net::parseServer(o.server)) return "--server needs host:port, not '" + o.server + "'";
        } else if (a == "--screenshot") {
            if (!value(o.screenshot)) return "--screenshot needs a path";
        } else if (a == "--telemetry-out") {
            if (!value(o.telemetryOut)) return "--telemetry-out needs a path";
        } else if (a == "--settings") {
            if (!value(o.settingsPath)) return "--settings needs a path";
        } else if (a == "--records-file") {
            if (!value(o.recordsPath)) return "--records-file needs a path";
        } else if (a == "--career-file") {
            if (!value(o.careerPath)) return "--career-file needs a path";
        } else if (a == "--stories-file") {
            if (!value(o.storiesPath)) return "--stories-file needs a path";
        } else if (a == "--story") {
            if (!value(v)) return "--story needs a number";
            if (v.size() != 1 || v[0] < '1' || v[0] > '6') return "--story needs a number from 1 to 6";
            o.story = v[0] - '1';
        } else if (a == "--chapter") {
            if (!value(v)) return "--chapter needs a number";
            if (v.size() != 1 || v[0] < '1' || v[0] > '7') return "--chapter needs a number from 1 to 7";
            o.chapter = v[0] - '0';
        } else if (a == "--card-file") {
            if (!value(o.cardPath)) return "--card-file needs a path";
        } else if (a == "--chalk-file") {
            if (!value(o.chalkPath)) return "--chalk-file needs a path";
        } else if (a == "--rank-file") {
            if (!value(o.rankPath)) return "--rank-file needs a path";
        } else if (a == "--match-file") {
            if (!value(o.matchPath)) return "--match-file needs a path";
        } else if (a == "--training-file") {
            if (!value(o.trainingPath)) return "--training-file needs a path";
        } else if (a == "--exercise") { // lesson1..lesson7, drill1..drill12
            if (!value(v)) return "--exercise needs a name";
            v = lower(v);
            const bool lesson = v.rfind("lesson", 0) == 0;
            const std::string digits = lesson ? v.substr(6) : (v.rfind("drill", 0) == 0 ? v.substr(5) : "");
            int n = 0;
            const auto [end, ec] = std::from_chars(digits.data(), digits.data() + digits.size(), n);
            if (ec != std::errc{} || end != digits.data() + digits.size() || n < 1 || n > (lesson ? training::kLessons : training::kDrills))
                return "unknown --exercise '" + v + "'";
            o.exercise = n - 1 + (lesson ? 0 : training::kLessons);
        } else if (a == "--seed") {
            if (!value(v)) return "--seed needs a number";
            const auto [end, ec] = std::from_chars(v.data(), v.data() + v.size(), o.seed);
            if (ec != std::errc{} || end != v.data() + v.size() || o.seed < 1) return "--seed needs a whole number from 1";
        } else if (a == "--help" || a == "-h") {
            return "help";
        } else {
            return "unknown option '" + a + "'";
        }
    }
    return {};
}

} // namespace snooker::app
