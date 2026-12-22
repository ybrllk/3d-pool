# Chinese 9-Ball Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Chinese tournament 9-ball (大金 / 小金 / 普胜, first to a score) as a choice inside the 9-Ball menu.

**Architecture:** A new `ChineseNineBallRules` behind `IRuleset` with its own `GameRulesetType`. `MatchController` learns points matches through general questions to the rule set and never names a mode. The home screen keeps three columns; a Rules tile picks the type.

**Tech Stack:** C++20, Raylib 5.5, Dear ImGui, Catch2, CMake. Run natively in this session.

**Spec:** `docs/superpowers/specs/2026-12-22-chinese-nine-ball-design.md`

## Global Constraints
- `src/core` stays pure and deterministic: no allocation per step, no change to ball movement, seeded RNG only.
- `match_controller` must not special-case a mode. American 9-ball, 8-ball and snooker tests pass unedited.
- No organiser's or maker's name in the game (`branding_check`). Warning-clean on GCC and MSVC.
- Points 10 / 7 / 4; foul 1, third foul in the rack 2. Targets 20, 30, 50, 100; default 30. Box 420 mm. 4 cushions, 3 crossings.
- No push until the user has seen pictures and said yes.

## Review Focus
1. A foul point reaches the target mid-rack: the match ends at once, and nobody can shoot (Task 3).
2. The 9 drops on a weak break: back on its spot, no win, table still playable (Task 2).
3. Restart, rematch or undo after points were won: totals go back, never double (Task 3).
4. A ball jumps off the table: the 9 is spotted, any other ball stays off and is not "the ball on" (Task 2).
5. Five tiles in a 1280x720 window: no overlap, text readable (Task 5).

---

### Task 1: What the physics and table report
**Files:** `src/core/types.hpp`, `table_geometry.{hpp,cpp}`, `physics_solver.cpp`; tests `tests/test_physics.cpp`.
**Produces:** `ShotTelemetry::pastHeadStringMask`, `ShotTelemetry::offTableMask` (`uint32_t`, bit per ball id, cleared by `reset()`); `TableSpec::breakBoxSideGap = 0.0`; `TableGeometry::createNineBallRack(uint64_t seed, bool nineOnSpot = false)`.
- [x] Failing tests: a ball rolled over the head line sets only its bit and keeps it after coming back; one stopping just short does not; with `breakBoxSideGap = 0.42`, x = ±0.21 is behind the head string and ±0.215 is not, and clamping lands inside; `nineOnSpot` rack has 9 on the foot spot, 1 nearest the head, 2 furthest, 3-8 vary with the seed, no overlaps; the default rack is unchanged.
- [x] Implement. The mask is written at the end of each step, from positions only. Run `[physics]`, then commit.

### Task 2: The rule set
**Files:** create `src/core/chinese_nineball_rules.{hpp,cpp}`, `tests/test_chinese_nineball_rules.cpp`; modify `ruleset_types.hpp`, `ruleset.{hpp,cpp}`, `CMakeLists.txt`.
**Produces:**
- `GameRulesetType::ChineseNineBall = 3` ("Chinese 9-Ball"); `isNineBall(type)`; `TurnPhase::BreakDecision`.
- `enum class BreakChoice { Play, MakeBreakerPlay, Rebreak, MakeBreakerRebreak }`; `enum class RackResult { None, BigGold, SmallGold, Win, ThreeFouls, Conceded }`.
- `RulesState`: `rackPoints`, `carriedPoints`, `rackFouls` (`std::array<int,2>`), `targetPoints`, `rackResult`, `breakChoices` (bit per `BreakChoice`), `breakCrossings`, `reracks`, `rackSeed`, `goldRun`, `fullTableVisit`.
- `IRuleset`: `scoresPoints()`, `nextBreaker(int breaker, int rackWinner)` (default: the other player), `applyConcede(RulesState&, const TableState&, int loser)`, `applyBreakChoice(RulesState&, TableState&, BreakChoice)`, `clearancePoints(const RulesState&)` (points for clearing from here in this visit).
- [x] Failing tests, one per row of the spec's Break and Points tables and one per "unclear" item, plus Review Focus 2 and 4.
- [x] Implement, register, run `[chinese9]` and `[rules]`, commit.

### Task 3: Points matches in the controller
**Files:** `src/core/match_controller.{hpp,cpp}`; tests in `tests/test_chinese_nineball_rules.cpp`.
**Produces:** `MatchConfig::targetPoints = 30`; `int playerPoints(int player) const`; `void applyBreakChoice(BreakChoice)`.
- [x] Failing tests: totals add up over racks; reaching the target by a rack or by a foul gives `MatchOver` at once; winner breaks next here, players still alternate in the other modes; restart puts back the rack's points; rematch starts at 0-0; concede gives 7 or 4; practice scores nothing, names the gold, and plays on after a weak break.
- [x] Implement, run all tests, commit.

### Task 4: Computer player
**Files:** `src/core/ai_player.{hpp,cpp}`, `match_controller.cpp`; tests in `tests/test_ai.cpp`.
**Produces:** `BreakChoice AIPlayer::chooseBreakChoice(const IRuleset&, const RulesState&, const TableState&) const`.
- [x] Failing tests: re-breaks with no pot on, plays with one, always plays after two re-racks, only picks allowed choices; takes an early 9 that wins the match; Pro declines a 7 for a 10 with one easy ball left while Easy takes it with many left; computer matches at three levels finish.
- [x] Implement: an early 9 is declined when `chance^ballsLeft * clearancePoints > points gained`, with `chance` a typical pot for this player on this table. Commit.

### Task 5: Menu, settings, launch option
**Files:** `home_model.{hpp,cpp}`, `menus.cpp`, `app_settings.hpp`, `settings_io.cpp`, `launch_options.cpp`, `game_app.cpp`; tests in `tests/test_camera_audio.cpp`.
**Produces:** `StartChoice::chineseNine`, `StartChoice::target = 30`; `playedMode(const StartChoice&)`; `homeTiles(const StartChoice&)` giving the tile ids in order (Rules is id 4, drawn first); settings `match.nine_ball_rules=american|chinese`, `match.target`; `--mode 9ball-cn`.
- [x] Failing tests: tile order and stepping, targets wrap, settings round trip, launch option, Review Focus 5 on the layout.
- [x] Implement, commit.

### Task 6: Match screen
**Files:** `hud.{hpp,cpp}`, `hud_layout.{hpp,cpp}`, `menus.{hpp,cpp}`, `imgui_raylib.{hpp,cpp}`, `fonts_data.*`, `scripts/embed_fonts.sh`, `assets/fonts/`, `game_app.cpp`, renderer cloth or overlay for the break box.
**Produces:** `rackResultText(RackResult)` → Chinese and English names; `breakChoiceLabel(BreakChoice)`; HUD target; weak-break panel; rack-end panel.
- [x] Failing tests for the text helpers, header ("First to 30") and pill score. Implement. Look at screenshots of each state at 1600x900 and 1280x720. Commit.

### Task 7: Whole-game checks and docs
- [x] Soak and tier tests cover the mode; `run_e2e.py` gains `13_chinese_nineball.png`; built-in E2E mode list gains it.
- [x] Re-measure break pass rates with the new rack. Update `PROJECT.md`, `README.md`, `TEST_INFRA.md`.
- [x] Full ctest, Windows cross build, `run_e2e.py`, physics-reviewer; fix findings; previews to the user; ask before pushing (waiting for the user).
