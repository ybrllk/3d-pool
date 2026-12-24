# Career Stories Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to
> implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** six short stories in the career, each with seven chapters: a scene, a match with something special, an ending.

**Architecture:** a story is data (`src/app/story/`, Raylib-free, unit-tested). One engine turns a chapter into a `MatchConfig` and a
`MatchStanding`, watches the match, and says what comes next. The people are drawn by the software canvas the cues and the card use. The Stories tab
and the scene follow the Career and Card screens: a model with places and words, and a drawing file.

**Tech Stack:** C++20, Raylib 5.5 (GL 3.3), Dear ImGui 1.91.6, Catch2 3.7.1, CMake.

**Spec:** `docs/superpowers/specs/2026-12-24-career-stories-design.md` (pictures beside it)

## Global Constraints
- Stories are data. No story has code of its own, and `src/core/` keeps no story rules.
- 7 chapters each; a scene is five or six steps of one or two sentences; one or more choices; two endings with the same prize.
- People are flat, without faces. No real names, places or events. Nothing about betting money. No voices, no filmed scenes.
- All stories are open from the start; chapters open one after the other. Losing never loses progress.
- Stars: win, no fouls, 4 in a row unless the chapter says otherwise. 40 Chalk a chapter, once. The prize once, for the first ending.
- Story matches pay Chalk but do not touch records, titles, the chart or the career ladder. The scoreboard shows the hero's name.
- Progress and the unfinished chapter are files of their own, with a backup. A Ladder match does not replace the chapter, nor the other way round.
- Every line through `tr`/`trf` in English and Chinese, no idioms that work in only one. Pictures at most 10 MB in all, sharp at 1280 x 720 and above.
- Nothing is allocated during a shot. No warnings (GCC `-Wall -Wextra -Wpedantic`, MSVC `/W4`). A Catch2 test with each change.
- Mouse, keyboard and controller. Commit locally; push only after the owner has seen pictures and agreed.

## Decided while planning
- The three heroes the spec has "in short" get the chapters below. Rivals keep their Ladder name and style; new faces are Hal Pottinger, Dora Finch,
  Bram Teller and Rosa Quint.
- A **power limit** is the most the player's cue will do: the pull stops there and the power bar shows the end. Breaks have their own limit, as a
  soft break is rarely legal; a test shows that a break at each limit used is legal at least nine times in ten.
- **Tomas's soft shots** are such a limit: 35 % in chapter 1, then 45, 45, 60, 75, and none.
- Who is in **Juno's** corner changes what the game can already set: pockets, shot clock and score. It never takes away the player's own aim line.
- **The score to reach alone** is a small counterpart of `training::Flow`: a frame of snooker by practice rules, five tries.
- After three losses: "Easier rival" takes 0.15 off the skill, again and again down to 0, and "Go on" (not in the last chapter) leaves no star and no Chalk.
- Prizes: Brass lamp + "Keeper of the Hall", First light + "Early Bird", No number + "Nobody" as in the spec. The other three give a title and an
  item each, new: "Second Wind" + frame **Mended**, "Local Now" + ball **Two sides**, "Do Not Disturb" + background **Quiet room**.
- Story stars are not career stars: the Golden dragon still asks for the 60 of the Ladder. (Ask the owner once they have played.)

## The three heroes the spec left open
**The Other Hand** (Tomas Rell, Chinese 8-ball; the numbers are the power limit for shots)

| | Chapter | Match | What is special |
|---|---|---|---|
| 1 | The drawer | Teacup Benny, 1 rack | 35 %, and Benny breaks |
| 2 | Soft hands | Auntie Fen, best of 3 | 45 % |
| 3 | Doctor's orders | Loud Marlow, best of 3 | 45 %, against the loudest break in town |
| 4 | **The strap** | *Leave it on:* Captain Sable, best of 3, 60 %. *Take it off:* Captain Sable, best of 5, full power, starting 0 - 1 | The choice |
| 5 | The old hall | Mei Harrow, best of 5 | 75 % |
| 6 | Full swing | Ruby Vance, best of 5 | None: full power for the first time |
| 7 | The pupil | Lin Ashdown, best of 7 | Learned from Tomas's old matches: plays position as he did |

Endings: *One more season* or *The other hand* (he teaches; Lin gets the cue from the drawer).

**New Rules** (Kofi Lindqvist, American and Chinese 9-ball, Chinese 8-ball)

| | Chapter | Match | What is special |
|---|---|---|---|
| 1 | Last stop | Jet Moreno, American 9-ball, best of 3 | The last evening of the tour |
| 2 | Wrong table | Quick Dominic, Chinese 8-ball, best of 3 | Starts 0 - 1. New: solids and stripes, smaller pockets |
| 3 | Say it first | Auntie Fen, Chinese 8-ball, best of 3 | New: the pocket of the 8 is called |
| 4 | **Two posters** | *The points game:* Coin-Flip Carlo, Chinese 9-ball to 15. *The eights:* Loud Marlow, Chinese 8-ball, best of 5 | The choice |
| 5 | Big Gold | Hammer Ostrow, Chinese 9-ball to 20 | New: what the golds pay |
| 6 | Both halls | Rosa Quint, American 9-ball, then Mei Harrow, Chinese 8-ball, 1 rack each | Lose one, start again |
| 7 | House rules | Thunder Brandt, Chinese 9-ball to 30 | The city final |

Endings: *New address* or *The old tour, again* (he starts a small one of his own).

**The Quiet Room** (Juno Vale, snooker and Chinese 8-ball; three choices)

| | Chapter | Match | What is special |
|---|---|---|---|
| 1 | Door closed | Alone at the table | Score 25 in one visit, five tries. Third star: 40 |
| 2 | **Who drives** | Hal Pottinger, snooker, 1 frame. *The coach:* he leads 20 - 0, larger pockets. *The sponsor:* cameras, clock of 25 s | The first choice |
| 3 | Everybody's plan | Ruby Vance, Chinese 8-ball, best of 3 | 30 seconds a shot |
| 4 | **The empty chair** | Professor Quill, snooker, best of 3. *A parent comes:* no clock, starts 0 - 1 (late). *Nobody:* clock of 30 s | The second choice |
| 5 | The interview | Wildcard Ines, snooker, best of 3 | Third star: a frame without a foul |
| 6 | **Phone off** | Lin Ashdown, Chinese 8-ball, best of 5. *Off:* 45 s, tighter pockets. *On:* starts 1 - 0 up, 20 s | The third choice |
| 7 | The quiet room | Silk Okoro, snooker, best of 5 | The final |

Endings: *Leave the door open* or *Close it for a year*.

## Review Focus
1. The game is closed in a scene, between the matches of "Three names", or in a match with a score of its own: it goes on there, with that start. (Tasks 3, 5)
2. "Restart rack" and "Next rack" in a chapter that began at 0 - 1, from a position or with a power limit: the first goes back to the chapter's own start, the second plays a normal rack. (Task 3)
3. A key held to skip a scene, or pressed twice, neither shoots, nor chooses, nor starts the match by accident. (Task 5)
4. A story match left for a Ladder match and the other way round: each is still there, and neither books anything for the other. (Task 3)
5. `stories.ini` damaged, from a newer version, or claiming a later chapter without the earlier ones: nothing is given away and nothing lost without a word. (Task 2)

## Files
| File | Holds |
|---|---|
| `src/app/story/story.hpp` | The shape of a story: `Line`, `Scene`, `Bout`, `Choice`, `Chapter`, `Ending`, `Story` |
| `src/app/story/stories.cpp`, `one file per hero` | The six stories |
| `src/app/story/progress.{hpp,cpp}` | Chapters, stars, choices, losses, endings; `stories.ini` |
| `src/app/story/play.{hpp,cpp}` | From a chapter to a match and back: starts, limits, stars, what comes next |
| `src/app/story/people.{hpp,cpp}` | The flat people, painted once |
| `src/app/ui/story_model.{hpp,cpp}`, `story_screen.cpp`, `scene_screen.cpp` | The Stories tab, the path, the scene, the card before a match, the result |
| `src/app/story_play.cpp` | The part of `GameApp` about stories |
| `tests/test_story.cpp`, `tests/test_story_ui.cpp` | `[story]` |

---

### Task 1: The shape of a story, and Four Tables
**Interfaces, produced:**
```cpp
namespace snooker::story {
inline constexpr int kStories = 6, kChapters = 7;
enum class Start : uint8_t { Rack, FourEach, FiveReds };  // Positions, checked legal by a test
struct Rival { text::Key name; AIStyle style; int ladder = -1; };          // `ladder`: whose cue and intro
struct Bout {                                                              // One match
    int rival; double skill; GameRulesetType game; bool chineseNine; int length;   // Best of, or points
    PocketSize pockets; int clock = 0; std::array<int, 2> score{}, points{};
    double power = 1.0, breakPower = 1.0; int firstBreaker = 0; Start start = Start::Rack; text::Key board = {}; // The name on the scoreboard
};
struct Star { enum class Kind : uint8_t { Run, Break, NoFoulFrame, Alone } kind = Kind::Run; int value = 4; };
struct Line { int who; text::Key says; };                                  // -1: nobody speaks
struct Option { text::Key label, note; std::vector<Bout> bouts; };
struct Chapter { text::Key title, special; std::vector<Line> scene; std::vector<Option> options; Star third; int alone = 0; std::vector<Line> after; };
struct Ending { text::Key title; std::vector<Line> scene; };
struct Story { const char* id; text::Key title, hero, game, pitch; std::vector<Chapter> chapters; std::array<Ending, 2> endings; items::Thing item, title_; };
const std::vector<Story>& stories();                                       // Built once
}
```
- [ ] Tests: ids unique; 7 chapters; 1 option or 2; at least one choice before the last chapter; scenes of 3 to 6 lines, a line at most 150 characters in
  English and 60 in Chinese; skills do not fall from chapter to chapter within a story, the final between 0.6 and 0.9; every rival, item and key exists; numbers of
  Four Tables as in the spec's table. RED, then the types and Four Tables. GREEN. Commit.

### Task 2: Progress
**Produced:** `struct Done { bool won; uint8_t stars; bool paid; int8_t choice; int losses; int easier; }`; `struct Progress { std::array<std::array<Done, 7>, 6>
chapters; std::array<uint8_t, 6> endings; }`; `open(story, chapter)`, `next(story)`, `finished(story)`; `record(Progress&, story, chapter, Result) -> News`;
`parse/serialize/load/save`, `storiesFile(userDir)`.
- [ ] Tests: chapters open in order; stars once won stay; Chalk 40 once, none for "Go on"; the offer after three losses, not in chapter 7; the prize with the first
  ending, not the second; played again with the other choice; damaged, cut off, newer, or out of order: set aside and said. `items::How::Story` becomes real:
  `Holdings::stories`, a bit per finished story, with the three new items and six titles. RED, build, GREEN. Commit.

### Task 3: From a chapter to a match and back
**Produced:** `MatchConfig configOf(const Bout&, uint64_t seed, int easier)`; `std::optional<MatchStanding> startOf(const Bout&, const MatchConfig&)`;
`class Run { ... Event observe(const MatchController&, ...) }` with `Won, Lost, NextBout, AgainFromStart`; `stroke` takes `setPowerLimit(shot, breakShot)`.
- [ ] Tests: each start is what the card promises (score, points, balls, clock, pockets, who breaks); the positions are legal with no ball touching; the limit holds for the
  pull, for push-through and for the controller, and breaks at it are legal 9 in 10; restart goes to the chapter's start; Three names starts again after a loss;
  the score alone counts one visit and five tries; a computer player finishes every bout; saved and continued in a file of its own (`story-match.dat`), the
  Ladder's untouched; no records, titles, shots or ladder progress booked. RED, build, GREEN. Commit.

### Task 4: The people
**Produced:** `struct Person { hair, skin, clothes, extras }` as data; `Picture paintPerson(int person, int height)`; heroes, rivals and new faces (about 24).
- [ ] Tests: no two alike; nothing where a face would be; painted in under 30 ms at 720 pixels; the whole cast at most 10 MB in memory. Pictures of all, looked at beside
  the spec's. Commit.

### Task 5: The screens
- [ ] Career gets two tabs, The Ladder and Stories. Heroes as columns, Start or Continue, the path of numbered balls with stars, the scene, the choice, the card before a
  match, the result with "Easier rival" and "Go on", the ending and the prize. Mouse, keys, controller; `--overlay story|story_path|story_scene|story_choice|story_card|story_result|story_ending`.
- [ ] Tests: places at 1024 x 576, 1280 x 1024, 2560 x 1080; every line of every story fits its box in both languages; steps and holding to skip; the Review Focus's third line.
  E2E stage `stories`: Four Tables from the first scene to the first match, lost three times, eased, won, closed and continued, the choice, the ending. Commit.

### Task 6: The other five stories
- [ ] Night Shift, No Name, The Other Hand, New Rules, The Quiet Room: scenes in both languages, bouts from the tables, tests of Task 1 for each. One commit a story.
- [ ] The computer plays every bout of all 42 chapters to its end (soak, `scripts/run_all_tests.sh`): none hangs, none is lost by rule before the player's first shot.

### Task 7: Full checks
- [ ] Both manuals, README, `PROJECT.md`; fonts and `docs/chinese_text.md`; gallery pictures; all E2E stages at 1280x720 and 1440x900; Windows app and tests; GitHub's MSVC rules
  (no braced lists of pairs in structured-binding loops); a fresh reviewer with the Review Focus; one fix pass. Commit. Show pictures and ask before pushing.
