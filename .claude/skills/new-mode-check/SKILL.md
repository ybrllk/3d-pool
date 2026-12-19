---
name: new-mode-check
description: Checklist for adding or changing a 3d-pool game mode or ruleset (Heyball, 9-Ball, Snooker). Use when implementing M2 rules or touching IRuleset, match_controller, or racks.
---

# New game mode / ruleset checklist

Read the interface in `PROJECT.md` section "Multi-Mode Ruleset & MatchController" first.

1. **Interface**: implement `IRuleset` in `src/core/<mode>_rules.{hpp,cpp}`. `match_controller` must not branch on mode.
2. **Rack and table**: use the rack builder in `table_geometry.*`; don't hardcode ball positions in the rules file.
3. **Rules to cover** (write a test for each): legal first contact, pocketing and turn continuation, foul types and penalty, ball-in-hand or push-out, win/loss conditions, scratch on the break, shot clock (Heyball optional 45 s + 30 s extension), 3-foul rule (9-Ball).
4. **Determinism**: AI and replay use seeded RNG only; replay must reproduce the same `ImpactEvent` sequence.
5. **Tests**: add `tests/test_<mode>_rules.cpp`, register it in `CMakeLists.txt`, and keep all existing tests green (25/25 baseline).
6. **E2E hooks**: check `tests/e2e/e2e_tests.cmake` M2 gating still detects the new headers; update `TEST_INFRA.md` if feature coverage changes.
7. **Finish**: run `test-runner`, then `physics-reviewer`, then update the milestone status in `PROJECT.md`.
